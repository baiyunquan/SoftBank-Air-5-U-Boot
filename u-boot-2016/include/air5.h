/* SPDX-License-Identifier: GPL-2.0 */
#ifndef __AIR5_H
#define __AIR5_H

#define AIR5_BUF 0x4c000000UL
#define AIR5_MAX (160U << 20)
#define AIR5_FIT 0x44000000UL
#define AIR5_FIT_MAX (40U << 20)

struct httpd_instance;
struct block_dev_desc;
extern bool auto_action_pending;
extern bool air5_transfer_busy;
bool air5_upload_busy(void);
bool air5_board(void);
void air5_register_uri_handlers(struct httpd_instance *inst);
int air5_max_lun(struct block_dev_desc *disk);
int air5_scsi(struct block_dev_desc *disk, bool flush);
void air5_boot_prepared(void);
bool air5_fit_ok(size_t bytes);
int air5_prepare_external(void);
int air5_prepare_internal(bool boot);
struct block_dev_desc *air5_data_disk(void);
void air5_backup_cancel(void);
int air5_backup_open(char *json, size_t len);
int air5_backup_chunk(const char *session, const char *offset, size_t *bytes,
		      const char **digest);
int air5_scan(char *buf, size_t len);
int air5_read_virtual(const char *name, size_t *bytes);
int air5_restore(size_t bytes);
int air5_stock(size_t bytes);
#endif
