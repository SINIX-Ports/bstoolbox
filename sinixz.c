/*
 * SCSI access on SINIX-Z (Intel): pass through of SNI's SCSI administration
 * driver sadm, /dev/sadm. A device is named controller.target[.lun], see
 * "bstoolbox -a"; a device node is not needed.
 *
 * Part of the SINIX / Reliant UNIX port of bstoolbox.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <sys/types.h>
#include <sys/param.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
typedef int spl_t;                      /* kernel type sadmif.h relies on */
#include <sys/sadmif.h>

#include "os.h"

extern int verbose;

/* not in the libc of SINIX-Z */
int strcasecmp(const char *a, const char *b)
{
	int x, y;

	do {
		x = *a++ & 0xff;
		y = *b++ & 0xff;
		if (x >= 'A' && x <= 'Z')
			x += 'a' - 'A';
		if (y >= 'A' && y <= 'Z')
			y += 'a' - 'A';
	} while (x == y && x != 0);
	return x - y;
}

#define SADM		"/dev/sadm"
#define TIMEOUT_2S	15              /* 30 s, sadm counts in 2 s */

static int d_ctrlr, d_target, d_lun;    /* one open device is enough here */

static int parse(const char *s, int *c, int *t, int *l)
{
	char rest;

	*l = 0;
	if (sscanf(s, "%d.%d.%d%c", c, t, l, &rest) == 3 ||
	    sscanf(s, "%d.%d%c", c, t, &rest) == 2)
		return *c >= 0 && *t >= 0 && *l >= 0 ? 0 : -1;
	return -1;
}

int scsi_open(char *path, int readonly)
{
	int fd;
	struct returninq ri;

	if (parse(path, &d_ctrlr, &d_target, &d_lun) != 0) {
		fprintf(stderr, "Device must be controller.target[.lun], see bstoolbox -a\n");
		errno = EINVAL;
		return -1;
	}
	if ((fd = open(SADM, readonly ? O_RDONLY : O_RDWR)) < 0)
		return -1;
	memset(&ri, 0, sizeof(ri));
	ri.desc.attnr = -1;
	ri.desc.ctrlr = d_ctrlr;
	ri.desc.target = d_target;
	ri.desc.lun = d_lun;
	if (ioctl(fd, SADM_GETINQUIRY, &ri) < 0) {
		close(fd);
		errno = ENXIO;
		return -1;
	}
	return fd;
}

int scsi_close(int dev)
{
	return close(dev);
}

static int scsi_xfer(int dev, unsigned char *cmd, int cmd_len,
                     unsigned char *buf, int buf_len, int dir)
{
	struct returnpass rp;
	int i;

	if (cmd_len < 6 || cmd_len > (int)sizeof(scsicmd)) {
		errno = EINVAL;
		return -1;
	}
	if (verbose) {
		printf("SCSI %s %5d bytes:", dir == DIR_OUT ? "to  " : "from", buf_len);
		for (i = 0; i < cmd_len; i++)
			printf(" %02x", cmd[i]);
		printf("\n");
		fflush(stdout);
	}
	memset(&rp, 0, sizeof(rp));
	rp.desc.attnr = -1;
	rp.desc.ctrlr = d_ctrlr;
	rp.desc.target = d_target;
	rp.desc.lun = d_lun;
	rp.buffer = (char *)buf;
	rp.len = buf_len;
	memcpy(rp.cmd, cmd, cmd_len);
	rp.timeout = TIMEOUT_2S;
	rp.cmdlen = cmd_len;
	rp.direction = buf != NULL && buf_len > 0 ? dir : DIR_NO;
	if (ioctl(dev, SADM_PASSTHROUGH, &rp) < 0) {
		if (verbose)
			fprintf(stderr, "SADM_PASSTHROUGH: %s, status %d\n", strerror(errno), rp.status);
		return -1;
	}
	if (rp.status != HA_OK) {       /* > 0: SCSI status, < 0: HA_... */
		if (verbose)
			fprintf(stderr, "SADM_PASSTHROUGH: status %d\n", rp.status);
		errno = EIO;
		return -1;
	}
	return 0;
}

int scsi_send_command(int dev, unsigned char *cmd, int cmd_len, unsigned char *buf, int buf_len)
{
	return scsi_xfer(dev, cmd, cmd_len, buf, buf_len, DIR_IN);
}

int scsi_send_commandw(int dev, unsigned char *cmd, int cmd_len, unsigned char *buf, int buf_len)
{
	return scsi_xfer(dev, cmd, cmd_len, buf, buf_len, DIR_OUT);
}

int path_to_devnum(const char *path)
{
	int c, t, l;

	return parse(path, &c, &t, &l) == 0 ? t : -1;
}

int scsi_list(void)
{
	struct returnatt ra;
	struct returninq ri;
	int fd, i;

	if ((fd = open(SADM, O_RDONLY)) < 0) {
		perror(SADM);
		return 1;
	}
	memset(&ra, 0, sizeof(ra));
	if (ioctl(fd, SADM_GETATTACHEDUNITS, &ra) < 0) {
		perror("SADM_GETATTACHEDUNITS");
		close(fd);
		return 1;
	}
	for (i = 0; i < MAXATTACHABLES; i++) {
		if (ra.att[i] < 0 || (ra.att[i] == 0 && i > 0))
			continue;               /* unused entries */
		memset(&ri, 0, sizeof(ri));
		ri.desc.attnr = ra.att[i];
		if (ioctl(fd, SADM_GETINQUIRY, &ri) < 0)
			continue;
		printf("%d.%d.%d  %.8s %.16s %.4s\n", ri.desc.ctrlr, ri.desc.target,
		       ri.desc.lun, ri.inq + 8, ri.inq + 16, ri.inq + 32);
	}
	close(fd);
	return 0;
}

int get_scsi_path_for_iface(const char *ifname, char *out_path, size_t path_len)
{
	return -1;
}

int mediad_start(void) { return 0; }    /* no media daemon here */
int mediad_stop(void) { return 0; }
