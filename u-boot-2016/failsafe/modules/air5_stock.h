/* SPDX-License-Identifier: GPL-2.0 */
#ifndef AIR5_STOCK_H
#define AIR5_STOCK_H
#include "air5_layout.h"

/* The factory 29 MiB superfloppy has exactly one contiguous file at cluster 2.
 * Refuse any other geometry or directory instead of formatting unknown media.
 */
#define STOCK_SIZE (29U << 20)
#define STOCK_FAT (60U * 512)
#define STOCK_ROOT (121U * 512)
#define STOCK_DATA (153U * 512)
#define STOCK_CLUSTERS ((STOCK_SIZE - STOCK_DATA) / 2048)
#define STOCK_MAX (STOCK_CLUSTERS * 2048)

static inline unsigned int stock_length(const unsigned char *disk)
{
	const unsigned char *dir = disk + STOCK_ROOT, *fat = disk + 512;
	unsigned int i, size = air5_le32(dir + 64 + 28);
	static const unsigned char bpb[] = {
		0, 2, 4, 1, 0, 2, 0, 2, 0, 0xe8, 0xf8, 60, 0
	};
	static const char lfn[] = "uImage-initramfs.itb";
	static const unsigned char slot[] = {1,3,5,7,9,14,16,18,20,22,24,28,30};

	if (!size || size > STOCK_MAX || memcmp(disk + 11, bpb, sizeof(bpb)) ||
	    air5_le32(disk + 28) || air5_le32(disk + 32) ||
	    disk[510] != 0x55 || disk[511] != 0xaa ||
	    memcmp(disk + 54, "FAT16   ", 8) ||
	    memcmp(fat, fat + STOCK_FAT, STOCK_FAT) ||
	    air5_le32(fat) != 0xfffffff8 || dir[0] != 0x42 || dir[32] != 1 ||
	    dir[11] != 15 || dir[43] != 15 || dir[13] != 0x54 || dir[45] != 0x54 ||
	    memcmp(dir + 64, "UIMAGE~1ITB ", 12) || dir[96] ||
	    dir[84] || dir[85] || dir[90] != 2 || dir[91])
		return 0;
	for (i = 0; i < sizeof(lfn); i++) {
		unsigned int j = (i < 13 ? 32 : 0) + slot[i % 13];

		if (dir[j] != lfn[i] || dir[j + 1])
			return 0;
	}
	for (i = 0; i < STOCK_CLUSTERS; i++) {
		unsigned int count = (size + 2047) / 2048;
		unsigned int entry = i < count ? (i + 1 == count ? 65535 : i + 3) : 0;
		const unsigned char *q = fat + (i + 2) * 2;

		if ((q[0] | (unsigned int)q[1] << 8) != entry)
			return 0;
	}
	return size;
}

static inline int stock_replace(unsigned char *disk, const unsigned char *fit,
				unsigned int size)
{
	unsigned char *fat = disk + 512;
	unsigned int i, count, old;

	if (!size || size > STOCK_MAX || !(old = stock_length(disk)))
		return -1;
	count = (size + 2047) / 2048;
	memcpy(disk + STOCK_DATA, fit, size);
	if (size < old)
		memset(disk + STOCK_DATA + size, 0, old - size);
	for (i = 0; i < STOCK_CLUSTERS; i++) {
		unsigned int entry = i < count ? (i + 1 == count ? 65535 : i + 3) : 0;

		fat[4 + 2*i] = entry;
		fat[5 + 2*i] = entry >> 8;
	}
	memcpy(fat + STOCK_FAT, fat, STOCK_FAT);
	for (i = 0; i < 4; i++)
		disk[STOCK_ROOT + 64 + 28 + i] = size >> (8*i);
	return stock_length(disk) == size ? 0 : -1;
}
#endif
