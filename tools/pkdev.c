/* SPDX-License-Identifier: GPL-3.0-only */
/* What every handheld's tools/pkdev_<backend>.c shares: see pkdev.h. */
#include "pkdev.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

/* The kernel's control structs, vendored as Diatom does (port/pixel2.c) */
struct pk_ctl_elem_id {
	unsigned int numid; int iface; unsigned int device, subdevice;
	unsigned char name[44]; unsigned int index;
};
struct pk_aes_iec958 {
	unsigned char status[24], subcode[147], pad, dig_subframe[4];
};
/* Every member kept, not only the one used: the ioctl number carries the
 * struct's size, and a union one member short is a different ioctl */
struct pk_ctl_elem_value {
	struct pk_ctl_elem_id id;
	unsigned int indirect: 1;
	union {
		union { long value[128]; long *value_ptr; } integer;
		union { long long value[64]; long long *value_ptr; } integer64;
		union { unsigned int item[128]; unsigned int *item_ptr; } enumerated;
		union { unsigned char data[512]; unsigned char *data_ptr; } bytes;
		struct pk_aes_iec958 iec958;
	} value;
	unsigned char reserved[128];
};
#define PK_CTL_ELEM_WRITE  _IOWR('U', 0x13, struct pk_ctl_elem_value)

void pkdev_ctl_write(int mixer, const char *name, long raw)
{
	struct pk_ctl_elem_value v;

	if (mixer < 0) return;
	memset(&v, 0, sizeof v);
	v.id.iface = 2;                     /* SNDRV_CTL_ELEM_IFACE_MIXER */
	snprintf((char *)v.id.name, sizeof v.id.name, "%s", name);
	/* Both channels: one written alone reads as a balance problem */
	v.value.integer.value[0] = raw;
	v.value.integer.value[1] = raw;
	ioctl(mixer, PK_CTL_ELEM_WRITE, &v);   /* no DAC, no USB control: fine */
}

int pkdev_read_int(const char *path)
{
	char buf[16];
	int fd = open(path, O_RDONLY | O_CLOEXEC);
	ssize_t r;

	if (fd < 0) return -1;
	r = read(fd, buf, sizeof buf - 1);
	close(fd);
	if (r <= 0) return -1;
	buf[r] = '\0';
	return atoi(buf);
}
