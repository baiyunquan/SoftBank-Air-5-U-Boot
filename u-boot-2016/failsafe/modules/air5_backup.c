// SPDX-License-Identifier: GPL-2.0
/* One read-only LUN1 session. Keep the last chunk for a lost HTTP reply. */
#include <common.h>
#include <part.h>
#include <ipq_api.h>
#include <air5.h>
#include <u-boot/sha256.h>

#define CHUNK (2U << 20)

static struct {
	block_dev_desc_t *disk;
	u32 id, total, next, last, length;
	sha256_context ctx;
	char digest[65];
} backup;

void air5_backup_cancel(void)
{
	backup.disk = NULL;
}

int air5_backup_open(char *json, size_t len)
{
	block_dev_desc_t *d = air5_data_disk();

	air5_backup_cancel();
	if (!d || !d->block_read || d->lun != 1 || d->blksz != 512 ||
	    !d->lba || d->lba > AIR5_MAX / 512 ||
	    !is_memory_region_available(AIR5_FIT, CHUNK))
		return -1;
	backup.disk = d;
	backup.id++;
	backup.total = d->lba * 512;
	backup.next = backup.length = 0;
	backup.digest[0] = 0;
	sha256_starts(&backup.ctx);
	snprintf(json, len, "{\"ok\":true,\"id\":%u,\"bytes\":%u,\"chunk\":%u}",
		 backup.id, backup.total, CHUNK);
	printf("Air 5: LUN1 backup #%u, %u bytes\n", backup.id, backup.total);
	return 0;
}

static int number(const char *s, u32 *n)
{
	char *end;

	if (!s || !*s || strlen(s) > 9 || strspn(s, "0123456789") != strlen(s))
		return -1;
	*n = simple_strtoul(s, &end, 10);
	return *end ? -1 : 0;
}

int air5_backup_chunk(const char *session, const char *offset, size_t *bytes,
		      const char **digest)
{
	block_dev_desc_t *d = backup.disk;
	u32 id, pos, size, i;
	u8 hash[32];

	if (!d || number(session, &id) || id != backup.id ||
	    number(offset, &pos) || pos >= backup.total)
		return -1;
	if (pos == backup.next) {
		size = min_t(u32, CHUNK, backup.total - pos);
		if (d->block_read(d->dev, pos / 512, size / 512,
				  (void *)AIR5_FIT) != size / 512) {
			printf("Air 5: LUN1 read failed at LBA %u\n", pos / 512);
			air5_backup_cancel();
			return -2;
		}
		sha256_update(&backup.ctx, (const u8 *)AIR5_FIT, size);
		backup.last = pos;
		backup.length = size;
		backup.next += size;
		if (!(backup.next % (16U << 20)) || backup.next == backup.total)
			printf("Air 5: LUN1 %u/%u bytes\n", backup.next, backup.total);
		if (backup.next == backup.total) {
			sha256_finish(&backup.ctx, hash);
			for (i = 0; i < sizeof(hash); ++i)
				sprintf(backup.digest + i * 2, "%02x", hash[i]);
			printf("Air 5: LUN1 SHA256 %s\n", backup.digest);
		}
	} else if (!backup.length || pos != backup.last) {
		return -1;
	}
	*bytes = backup.length;
	*digest = backup.digest[0] ? backup.digest : NULL;
	return 0;
}
