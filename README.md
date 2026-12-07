# bstoolbox for SINIX and Reliant UNIX

This is a port of [bstoolbox](https://github.com/SonnyJim/bstoolbox) by
SonnyJim to the UNIX systems of Siemens Nixdorf: SINIX-L, SINIX-M and SINIX-Z
on Intel, and SINIX-N / Reliant UNIX on MIPS. bstoolbox talks to the
[BlueSCSI v2 Toolbox](https://bluescsi.com/docs/Toolbox): it lists, fetches
and sends files in the `/shared` directory of the BlueSCSI SD card, switches
CD images, shows the firmware log and changes the working directory.

The original README is kept as [README.upstream.md](README.upstream.md).
Only the SCSI access layer is new (`sinixz.c`, `reliant.c`); everything
else is the upstream code plus the fixes listed at the end.

## Tested

| Machine | System | SCSI host adapter | BlueSCSI firmware |
|---|---|---|---|
| RM200-C20 (MIPS R4700) | Reliant UNIX-N 5.45 | SYM53C810 onboard, synchronous 10 MB/s | v2024.02.22, v2026.08.17 |
| PCD-5T (Intel Pentium) | SINIX-Z 5.42 | Adaptec AHA-1540 | build host, `-a` only (no BlueSCSI) |
| WX200 (Intel 486) | SINIX-Z 5.42 | Adaptec AHA-1540, asynchronous | v2026.08.17 |
| MX300i (Intel 486, Multibus I) | SINIX-L 5.41 | NCR 53C710 on the CPU board, asynchronous | v2026.08.17 |

The Intel binary built on SINIX-Z 5.42 runs unchanged on SINIX-L 5.41.

## Building

```
make
```

`make` looks at `uname -s` and builds `bstoolbox` with the matching SCSI
layer: `*-N`, `*-P`, `*-Y` (MIPS) use `reliant.c`, `*-L`, `*-M`, `*-Z`
(Intel) use `sinixz.c`. `bswifi` is not built on these systems.

- SINIX-Z: the native SNI cc (SCDE) works. The code avoids `long long` and
  `//` comments for it.
- Reliant UNIX: the native CDS++ cc (`make CC=/opt/CDS++/bin/cc CFLAGS=-O`,
  O32) or gcc (`make CC=gcc`, tested with gcc 3.0.2).

## Devices

**Intel (SINIX-L/-M/-Z):** the program uses SNI's SCSI administration driver
`sadm` (`/dev/sadm`). A device is named `controller.target[.lun]`, no device
node is needed:

```
$ bstoolbox -a
0.0.0  MICROP   MC1588-15        AS0C
0.1.0  MICROP   MC1528-15        IC2B
0.6.0  TANDBERG  TDC 3600        -07:
$ bstoolbox 0.1 -s
```

**MIPS (Reliant UNIX):** a raw disk or CD node of the BlueSCSI device, for
example `/dev/ios0/rsdisk000s0`. `bstoolbox -a` lists the devices.

**Root:** `-a` works as a normal user on Intel. Everything that sends
commands to the device (`-i`, `-s`, `-g`, `-p`, ...) needs root: on Intel the
pass through of `sadm` is root only, on Reliant UNIX the device nodes are.

## Binaries

The releases carry ready binaries, all O32 / i386 ELF using the system
`libc.so.1`:

- `bstoolbox-i386`: SINIX-L, SINIX-M, SINIX-Z (built with the SNI cc on
  SINIX-Z 5.42)
- `bstoolbox-mips-cds`: Reliant UNIX / SINIX-N (built with CDS++ cc)
- `bstoolbox-mips-gcc`: the same, built with gcc 3.0.2

## Usage

As upstream, see `bstoolbox -h`. The options tested on these systems:

| Option | |
|---|---|
| `-a` | list SCSI devices |
| `-i` | BlueSCSI firmware, capabilities, device list |
| `-s` | list the working directory (normally `/shared`) |
| `-g num` | fetch a file, `-o dir` for the target directory |
| `-p file` | send a file |
| `-w`, `-W dir` | show / set the working directory (`-W /` shows the SD card root) |
| `-L` | fetch `log.txt` (switches to `/` and back, turns firmware debug off while fetching) |
| `-d 0/1` | firmware debug off / on |

Not tested here: CD switching (`-l`, `-c`). Not possible: `-D` (remove
file), the firmware has no remove command yet.

## Firmware notes

- Firmware before v2026.02 reports no capabilities. bstoolbox then uses
  small transfers and fixed list sizes. With v2024.02.22 sending a file
  failed on the RM200 (the file name arrived without its first character),
  v2026.08.17 works.
- "Toolbox API version 0 older than 1" is normal with v2026.08.17.
- In `bluescsi.ini`, give `SectorsPerTrack` together with
  `HeadsPerCylinder`. v2026.08.17 ignores `HeadsPerCylinder` alone and uses
  255/63 instead; SINIX then no longer finds the disk parameters it wrote
  at installation time.
- Synchronous hosts (53C810 on the RM200): if the host ever gets more data
  than its buffer holds, the driver resets the bus, and v2026.08.17 does
  not always recover from a reset during a synchronous transfer
  ([BlueSCSI-v2#467](https://github.com/BlueSCSI/BlueSCSI-v2/issues/467)).
  bstoolbox always gives the driver a buffer for the full requested
  blocks, so it does not cause this any more.

## Changes against upstream

- SCSI layers for SINIX (sadm pass through) and Reliant UNIX (`IOSSCSICMD`).
- Fetching a file: the host buffer always covers all requested blocks. A
  file that grows during the transfer (`log.txt` with debug on) could
  otherwise overflow it.
- `-L`: firmware debug is off while the log is fetched, so `log.txt` does
  not grow with the fetch itself.
- GET_FILE sets CDB bytes 7-8 to the buffer size (current firmware ignores
  them; proposed as an allocation length).
- Older firmware without capabilities is handled safely; return values are
  checked.
- `-i` sends the inquiry only once; directories show up as directories.
- `-W` copies the path into a writable buffer (the sadm driver refuses
  data out from read-only memory).

## License

GPL-3.0-or-later, as upstream. See [LICENSE](LICENSE).
