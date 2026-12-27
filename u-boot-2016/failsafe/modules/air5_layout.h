/* SPDX-License-Identifier: GPL-2.0 */
#ifndef AIR5_LAYOUT_H
#define AIR5_LAYOUT_H

#define AIR5_APPSBL_SIZE 0xa0000U
#define AIR5_APPSBL_OFF 0x200000U
#define AIR5_SB (4096U * 512 + 1024)
#define AIR5_HEADER (AIR5_SB + 1024)

static inline unsigned int air5_le32(const unsigned char *p)
{
	return p[0] | p[1] << 8 | p[2] << 16 | (unsigned int)p[3] << 24;
}

/* Only accept the whole, uncompressed SDX55 data disk, never the USB installer. */
static inline int air5_layout(const unsigned char *p, unsigned int bytes)
{
	const unsigned char *pt, *sb;
	unsigned int blocks, log_size;

	if (bytes < AIR5_HEADER || bytes % 512)
		return 0;
	pt = p + 446;
	sb = p + AIR5_SB;
	log_size = air5_le32(sb + 24);
	if (log_size > 2)
		return 0;
	blocks = (bytes - 4096 * 512) >> (10 + log_size);
	return p[510] == 0x55 && p[511] == 0xaa &&
		pt[4] == 0x83 && air5_le32(pt + 8) == 2048 &&
		air5_le32(pt + 12) == 2048 && pt[20] == 0x83 &&
		air5_le32(pt + 24) == 4096 &&
		air5_le32(pt + 28) == bytes / 512 - 4096 &&
		!pt[36] && !pt[52] && sb[56] == 0x53 && sb[57] == 0xef &&
		air5_le32(sb + 4) == blocks && !memcmp(sb + 120, "AIR5ROOT", 9);
}

static inline int air5_package(const unsigned char *p, unsigned int n)
{
	return n == AIR5_APPSBL_SIZE && !memcmp(p, "\177ELF\1\1\1", 7) &&
		air5_le32(p + 16) == 0x00280003 &&
		air5_le32(p + 24) == 0x4a900000 &&
		!memcmp(p + n - 48, "CKB01-APPSBL-v1", 16);
}
#endif
