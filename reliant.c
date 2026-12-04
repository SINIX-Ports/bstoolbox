/*
 * SCSI access on Reliant UNIX-N (MIPS): ioctl IOSSCSICMD of the ios drivers
 * on the raw disk nodes, e.g. /dev/ios0/rsdisk000s0 (root only).
 *
 * Part of the SINIX / Reliant UNIX port of bstoolbox.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <sys/types.h>
#include <sys/param.h>
#include <sys/ioctl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <sys/ioccom.h>
#include <sys/ios_ioi.h>

#include "os.h"

extern int verbose;

/* The names in ios_ioi.h are seen from the device, the opposite of the SCSI
 * phases: "DATAIN" goes to the device, "DATAOUT" comes from it. iosformat
 * uses DATAOUT for MODE SENSE and READ CAPACITY, DATAIN for MODE SELECT. */
#define FROM_DEVICE	SCSFDATAOUT
#define TO_DEVICE	SCSFDATAIN

#define TIMEOUT_S	30

/* ioctl() succeeds even if the device refused the command. scs_status then
 * holds the SCSI status in bits 8-15 and the sense key in bits 24-31. */
#define SCSI_STATUS(s)	(((s) >> 8) & 0xff)
#define SENSE_KEY(s)	(((s) >> 24) & 0xff)

int scsi_open(char *path, int readonly)
{
	return open(path, readonly ? O_RDONLY : O_RDWR);
}

int scsi_close(int dev)
{
	return close(dev);
}

static int one_command(int dev, unsigned char *cmd, int cmd_len,
                       unsigned char *buf, int buf_len, int dir, int *status)
{
	struct scsictl c;
	int r;

	memset(&c, 0, sizeof(c));
	memcpy(&c.scsi0, cmd, cmd_len);
	c.scs_addr = (char *)buf;
	c.scs_bytes = buf_len;
	c.scs_flags = SCSFQUIET | SCSFCDBLEN | SCSFTIMEOUT |
	              (buf != NULL && buf_len > 0 ? dir : SCSFNODATA);
	c.scs_cdblen = cmd_len;
	c.scs_timeout = TIMEOUT_S;
	r = ioctl(dev, IOSSCSICMD, &c);
	*status = c.scs_status;
	if (r >= 0 && SCSI_STATUS(c.scs_status) != 0 &&
	    !(SCSI_STATUS(c.scs_status) == 0x02 && SENSE_KEY(c.scs_status) == 1)) {
		errno = EIO;            /* anything but "recovered error" */
		return -1;
	}
	return r;
}

static int scsi_xfer(int dev, unsigned char *cmd, int cmd_len,
                     unsigned char *buf, int buf_len, int dir)
{
	int i, err, status;

	if (cmd_len < 6 || cmd_len > 12) {
		errno = EINVAL;
		return -1;
	}
	if (verbose) {
		printf("SCSI %s %5d bytes:", dir == TO_DEVICE ? "to  " : "from", buf_len);
		for (i = 0; i < cmd_len; i++)
			printf(" %02x", cmd[i]);
		printf("\n");
		fflush(stdout);
	}
	if (one_command(dev, cmd, cmd_len, buf, buf_len, dir, &status) >= 0) {
		if (verbose && status != 0)
			printf("scs_status 0x%08x\n", status);
		return 0;
	}

	err = errno;
	if (verbose)
		fprintf(stderr, "refused: %s, SCSI status 0x%02x, sense key 0x%x (scs_status 0x%08x)\n",
		        strerror(err), SCSI_STATUS(status), SENSE_KEY(status), status);
	errno = err;
	return -1;
}

int scsi_send_command(int dev, unsigned char *cmd, int cmd_len, unsigned char *buf, int buf_len)
{
	return scsi_xfer(dev, cmd, cmd_len, buf, buf_len, FROM_DEVICE);
}

int scsi_send_commandw(int dev, unsigned char *cmd, int cmd_len, unsigned char *buf, int buf_len)
{
	return scsi_xfer(dev, cmd, cmd_len, buf, buf_len, TO_DEVICE);
}

/* SCSI ID from [r]sdiskPPU[sN] or [r]stapePPU..., also behind a symbolic link
 * such as /dev/rcdrom0. U: one digit, 10-15 as a-f. */
int path_to_devnum(const char *path)
{
	char link[256];
	const char *p;
	int n;

	n = readlink(path, link, sizeof(link) - 1);
	if (n > 0) {
		link[n] = '\0';
		path = link;
	}
	p = strrchr(path, '/');
	p = p ? p + 1 : path;
	if (*p == 'r')
		p++;
	if ((strncmp(p, "sdisk", 5) == 0 || strncmp(p, "stape", 5) == 0) && strlen(p) >= 8) {
		p += 7;
		if (*p >= '0' && *p <= '9')
			return *p - '0';
		if (*p >= 'a' && *p <= 'f')
			return *p - 'a' + 10;
	}
	fprintf(stderr, "ERROR: cannot tell the SCSI ID from %s\n", path);
	return -1;
}

int scsi_list(void)
{
	static const char units[] = "0123456789abcdef";
	unsigned char cmd[6], inq[36];
	char path[64];
	int pp, u, fd, st, denied = 0;

	for (pp = 0; pp < 10; pp++)
		for (u = 0; u < 16; u++) {
			sprintf(path, "/dev/ios0/rsdisk%02d%cs0", pp, units[u]);
			if ((fd = open(path, O_RDONLY | O_NDELAY)) < 0) {
				if (errno == EACCES)
					denied = 1;
				continue;
			}
			memset(cmd, 0, sizeof(cmd));
			memset(inq, 0, sizeof(inq));
			cmd[0] = 0x12;          /* INQUIRY */
			cmd[4] = sizeof(inq);
			if (one_command(fd, cmd, sizeof(cmd), inq, sizeof(inq), FROM_DEVICE, &st) >= 0)
				printf("%-24s ID %-2d %.8s %.16s %.4s\n", path, u, inq + 8, inq + 16, inq + 32);
			close(fd);
		}
	if (denied)
		fprintf(stderr, "No permission for some devices, run as root\n");
	return 0;
}

int get_scsi_path_for_iface(const char *ifname, char *out_path, size_t path_len)
{
	(void)ifname; (void)out_path; (void)path_len;
	return -1;
}

int mediad_start(void) { return 0; }    /* no media daemon here */
int mediad_stop(void) { return 0; }
