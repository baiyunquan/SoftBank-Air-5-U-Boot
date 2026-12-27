// SPDX-License-Identifier: GPL-2.0
/* Exercise the production read path with real sectors or a synthetic LUN. */
#include <common.h>
#include <air5.h>
#include <part.h>

extern int open(const char *, int, ...);
extern int read(int, void *, unsigned);
extern int write(int, const void *, unsigned);
extern long long lseek(int, long long, int);
static int fd = -1, fail, reads;
static block_dev_desc_t disk;
static u8 window[2 << 20] __attribute__((aligned(128), section(".stage")));

bool is_memory_region_available(uintptr_t a, size_t n)
{
	return a == AIR5_FIT && n <= sizeof(window);
}

block_dev_desc_t *air5_data_disk(void) { return &disk; }

static ulong sectors(int dev, lbaint_t first, lbaint_t count, void *buf)
{
	long long off = (long long)first * 512;

	reads++;
	if (fail || buf != window || count > sizeof(window) / 512)
		return 0;
	if (fd < 0)
		memset(buf, first / 4096, count * 512);
	else if (lseek(fd, off, 0) != off || read(fd, buf, count*512) != count*512)
		return 0;
	return count;
}

int main(int argc, char **argv)
{
	char meta[160], offset[20];
	size_t n, pos;
	const char *sha;
	int seen;

	if (argc == 2 && (fd = open(argv[1], 0)) < 0)
		return 1;
	disk.lba = fd < 0 ? 140 * 2048 : lseek(fd, 0, 2) / 512;
	disk.blksz = 512;
	disk.block_read = sectors;
	if (!air5_backup_open(meta, sizeof(meta)))
		return 2;
	disk.lun = 1;
	if (air5_backup_open(meta, sizeof(meta)) ||
	    !air5_backup_chunk("1", "1", &n, &sha) ||
	    !air5_backup_chunk("2", "0", &n, &sha) ||
	    !air5_backup_chunk("1", NULL, &n, &sha))
		return 3;
	puts(meta);
	for (pos = 0; pos < disk.lba * 512; pos += n) {
		sprintf(offset, "%u", (unsigned)pos);
		if (air5_backup_chunk("1", offset, &n, &sha) || !n ||
		    (!!sha != (pos + n == disk.lba * 512)))
			return 4;
		seen = reads;
		if (air5_backup_chunk("1", offset, &n, &sha) || reads != seen)
			return 5;
		if (fd >= 0 && write(3, window, n) != n)
			return 6;
	}
	printf("backup_sha=%s\n", sha);
	if (air5_backup_open(meta, sizeof(meta)))
		return 7;
	fail = 1;
	if (air5_backup_chunk("2", "0", &n, &sha) != -2 ||
	    air5_backup_chunk("2", "0", &n, &sha) != -1)
		return 8;
	puts("Replay, out-of-order offsets, stale sessions and short reads passed");
	return 0;
}
