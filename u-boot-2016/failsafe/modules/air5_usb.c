// SPDX-License-Identifier: GPL-2.0
/* CKB01 USB topology: external FAT partition, internal whole-disk FAT + optional data. */
#include <common.h>
#include <command.h>
#include <console.h>
#include <dm.h>
#include <usb.h>
#include <part.h>
#include <fat.h>
#include <asm/io.h>
#include <ipq_api.h>
#include <air5.h>
#include "air5_stock.h"

#define EXT_XHCI 0x08a00000
#define INT_XHCI 0x08c00000
#define FIT_NAME "uImage-initramfs.itb"
#define STEP 2048U

struct gadget {
	block_dev_desc_t *boot, *data;
	bool writable;
};

static const char *boot_source;

static void output(unsigned int pin, int high)
{
	clrsetbits_le32(GPIO_CONFIG_ADDR(pin), 0x3f, 0x200);
	writel(high ? 2 : 1, GPIO_IN_OUT_ADDR(pin));
}

/* Original IPQ bootipq_usb inputs, not SDX55 GPIO numbers. */
static void inputs(void)
{
	clrbits_le32(GPIO_CONFIG_ADDR(6), 0x23f);
	clrbits_le32(GPIO_CONFIG_ADDR(44), 0x23f);
}

static ulong controller(block_dev_desc_t *d)
{
	struct usb_device *u = d->priv;

	if (!u || !u->controller_dev)
		return 0;
	return dev_get_addr(u->controller_dev);
}

/* Return file length separately so a damaged FIT can still be backed up. */
static int read_fit(block_dev_desc_t *d, int part, const char *name, size_t *bytes)
{
	char spec[16];
	block_dev_desc_t *selected;
	disk_partition_t info;
	loff_t len, got;

	snprintf(spec, sizeof(spec), "%x:%d", d->dev, part);
	if (get_device_and_partition("usb", spec, &selected, &info, 1) != part ||
	    selected != d || fat_set_blk_dev(d, &info) ||
	    fat_size(name, &len) || len < 1 || len > AIR5_FIT_MAX ||
	    !is_memory_region_available(AIR5_FIT, len) ||
	    fat_read_file(name, (void *)AIR5_FIT, 0, len, &got) || got != len)
		return -1;
	*bytes = len;
	return 0;
}

static bool component(const void *fit, int node, int type)
{
	int h;
	u8 t, arch;
	bool hash = false;

	if (node < 0 || !fdt_getprop(fit, node, "data", NULL) ||
	    fit_image_get_type(fit, node, &t) || t != type ||
	    fit_image_get_arch(fit, node, &arch) || arch != IH_ARCH_ARM64)
		return false;
	for (h = fdt_first_subnode(fit, node); h >= 0; h = fdt_next_subnode(fit, h)) {
		if (!strncmp(fdt_get_name(fit, h, NULL), "hash", 4)) {
			if (fdt_getprop(fit, h, "ignore", NULL))
				return false;
			hash = true;
		}
	}
	return hash && fit_image_verify(fit, node);
}

bool air5_fit_ok(size_t bytes)
{
	const void *fit = (void *)AIR5_FIT, *dt, *kernel;
	int conf, k, f;
	u8 comp, os, fcomp;
	ulong load, entry;
	size_t n, size;

	if (bytes < sizeof(struct fdt_header) || bytes > AIR5_FIT_MAX ||
	    fit_check_format(fit, bytes))
		return false;
	conf = fit_conf_get_node(fit, NULL);
	if (conf < 0 || fdt_getprop(fit, conf, "ramdisk", NULL) ||
	    fdt_getprop(fit, conf, "loadables", NULL))
		return false;
	k = fit_conf_get_prop_node(fit, conf, "kernel");
	f = fit_conf_get_prop_node(fit, conf, "fdt");
	if (!component(fit, k, IH_TYPE_KERNEL) || !component(fit, f, IH_TYPE_FLATDT) ||
	    fit_image_get_os(fit, k, &os) || os != IH_OS_LINUX ||
	    fit_image_get_load(fit, k, &load) || fit_image_get_entry(fit, k, &entry) ||
	    entry != load || fit_image_get_comp(fit, k, &comp) ||
	    fit_image_get_comp(fit, f, &fcomp) || fcomp != IH_COMP_NONE ||
	    fit_image_get_data(fit, k, &kernel, &size) || size < 18 ||
	    fit_image_get_data(fit, f, &dt, &n) || n < sizeof(struct fdt_header) ||
	    fdt_check_full(dt, n) || fdt_getprop(fit, f, "load", NULL))
		return false;
	if (comp == IH_COMP_GZIP) {
		size = air5_le32((const u8 *)kernel + size - 4);
		return load == 0x41000000 && size && size <= AIR5_FIT - load &&
			!fdt_node_check_compatible(dt, 0, "oppo,ckb01");
	}
	return comp == IH_COMP_NONE && load == 0x41080000 &&
		size <= AIR5_FIT - load &&
		!fdt_node_check_compatible(dt, 0, "qcom,ipq807x-hk09");
}

void air5_boot_prepared(void)
{
	const char *args = getenv("bootargs");
	size_t original = args ? strlen(args) : 0;
	char line[1024];
	int n;

	n = snprintf(line, sizeof(line), "%s air5.boot_source=%s",
		     args ? args : "", boot_source ? boot_source : "ram");
	if (n < 0 || n >= sizeof(line)) {
		boot_source = NULL;
		return;
	}
	setenv("bootargs", line);
	setenv("verify", "yes");
	inputs();
	udelay(300);
	output(5, 1);
	printf("Air 5: bootm 0x44000000 source=%s\n", boot_source ?: "ram");
	run_command("bootm 0x44000000", 0);
	puts("Air 5: bootm returned\n");
	line[original] = 0;
	setenv("bootargs", *line ? line : NULL);
	boot_source = NULL;
}

int air5_prepare_external(void)
{
	int i;
	size_t bytes;
	const char *name = getenv("hook_image");

	if (!name || !*name)
		name = FIT_NAME;
	puts("Air 5: probing external FAT partition 1\n");
	usb_stop();
	inputs();
	output(4, 1);
	output(12, 1);
	mdelay(300);
	if (usb_init())
		return -1;
	for (i = 0; i < usb_max_dev_avail(); i++) {
		block_dev_desc_t *d = usb_stor_get_dev(i);

		printf("Air 5: USB %d controller=%lx LUN=%d\n", i, controller(d), d->lun);
		if (controller(d) != EXT_XHCI || d->lun || d->blksz != 512)
			continue;
		if (read_fit(d, 1, name, &bytes) &&
		    (!strcmp(name, FIT_NAME) || read_fit(d, 1, FIT_NAME, &bytes)))
			continue;
		if (air5_fit_ok(bytes)) {
			boot_source = "external";
			return 0;
		}
	}
	return -1;
}

static int find_gadget(struct gadget *g)
{
	int i;
	ulong start;

	usb_stop();
	inputs();
	output(12, 0);
	start = get_timer(0);
	printf("Air 5: SDX55 request GPIO12=0, GPIO6=%u GPIO44=%u\n",
	       readl(GPIO_IN_OUT_ADDR(6)) & 1, readl(GPIO_IN_OUT_ADDR(44)) & 1);
	/* The modem boots independently. Don't repeatedly reset the bus while
	 * it is switching from debug USB to mass storage. */
	while ((readl(GPIO_IN_OUT_ADDR(6)) & 1) && get_timer(start) < 45000) {
		if (ctrlc())
			return -1;
		mdelay(101);
	}
	do {
		printf("Air 5: enumerate at +%lu ms, GPIO6=%u GPIO44=%u\n",
		       get_timer(start), readl(GPIO_IN_OUT_ADDR(6)) & 1,
		       readl(GPIO_IN_OUT_ADDR(44)) & 1);
		memset(g, 0, sizeof(*g));
		if (!usb_init()) {
			for (i = 0; i < usb_max_dev_avail(); i++) {
				block_dev_desc_t *d = usb_stor_get_dev(i);

				if (controller(d) != INT_XHCI || !d->lba)
					continue;
				printf("Air 5: internal USB %d LUN=%d sectors=%lu\n",
				       i, d->lun, (ulong)d->lba);
				if (d->blksz != 512 || d->lba > AIR5_MAX / 512)
					return -1;
				if (!d->lun && !g->boot)
					g->boot = d;
				else if (d->lun == 1 && !g->data)
					g->data = d;
				else
					return -1;
			}
			if (g->boot && (!g->data || g->data->priv == g->boot->priv))
				return 0;
		}
		usb_stop();
		mdelay(2500);
	} while (get_timer(start) < 75000 && !ctrlc());
	puts("Air 5: internal storage unavailable\n");
	return -1;
}

static bool stock_disk(struct gadget *g)
{
	struct usb_device *u = g->boot->priv;
	block_dev_desc_t *b = g->boot;
	const unsigned int sectors = STOCK_DATA / 512;

	return !g->data && b->lun == 0 && b->lba == STOCK_SIZE / 512 &&
		u->descriptor.idVendor == 0x05c6 && u->descriptor.idProduct == 0xf000 &&
		b->block_write && air5_max_lun(b) == 0 && air5_scsi(b, false) == 0 &&
		b->block_read(b->dev, 0, sectors, (void *)AIR5_FIT) == sectors &&
		stock_length((void *)AIR5_FIT);
}

static bool can_write(struct gadget *g)
{
	struct usb_device *u = g->boot->priv;
	block_dev_desc_t *d = g->data;
	size_t n;
	unsigned int count = AIR5_HEADER / 512;

	if (!d || !d->block_write || u->descriptor.idVendor != 0x05c6 ||
	    u->descriptor.idProduct != 0xf000 || d->lba < count ||
	    air5_max_lun(g->boot) != 1 ||
	    air5_scsi(g->boot, false) != 1 || air5_scsi(d, false) != 0 ||
	    read_fit(g->boot, 0, FIT_NAME, &n) || !air5_fit_ok(n) ||
	    d->block_read(d->dev, 0, count, (void *)AIR5_FIT) != count)
		return false;
	return air5_layout((const u8 *)AIR5_FIT, d->lba * 512);
}

int air5_scan(char *buf, size_t len)
{
	struct gadget g;

	if (find_gadget(&g))
		return -1;
	g.writable = can_write(&g);
	snprintf(buf, len, "{\"ok\":true,\"boot\":%lu,\"data\":%lu,\"write\":%s,\"stock\":%s}",
		 (ulong)g.boot->lba * 512, g.data ? (ulong)g.data->lba * 512 : 0,
		 g.writable ? "true" : "false", stock_disk(&g) ? "true" : "false");
	return 0;
}

enum operation { BACKUP, DATA_WRITE, STOCK_WRITE };

static int transfer(block_dev_desc_t *d, enum operation op)
{
	ulong pos, count;
	u8 *buf;

	if (!is_memory_region_available(AIR5_BUF, d->lba * 512) ||
	    (op == DATA_WRITE && d->lun != 1) ||
	    (op == STOCK_WRITE && (d->lun || d->lba != STOCK_SIZE / 512)))
		return -1;
	for (pos = 0; pos < d->lba; pos += count) {
		count = min_t(ulong, STEP, d->lba - pos);
		buf = (u8 *)AIR5_BUF + pos * 512;
		if (op != BACKUP) {
			if (d->block_write(d->dev, pos, count, buf) != count) {
				printf("Air 5: LUN%d write failed at LBA %lu\n", d->lun, pos);
				return -1;
			}
		} else if (d->block_read(d->dev, pos, count, buf) != count) {
			printf("Air 5: LUN%d read failed at LBA %lu\n", d->lun, pos);
			return -1;
		}
	}
	if (op == BACKUP)
		return 0;
	if (air5_scsi(d, true)) {
		printf("Air 5: LUN%d sync failed\n", d->lun);
		return -1;
	}
	for (pos = 0; pos < d->lba; pos += count) {
		count = min_t(ulong, STEP, d->lba - pos);
		buf = (u8 *)AIR5_BUF + pos * 512;
		if (d->block_read(d->dev, pos, count, (void *)AIR5_FIT) != count ||
		    memcmp(buf, (void *)AIR5_FIT, count * 512)) {
			printf("Air 5: LUN%d verify failed at LBA %lu\n", d->lun, pos);
			return -1;
		}
	}
	printf("Air 5: LUN%d readback verified\n", d->lun);
	return 0;
}

block_dev_desc_t *air5_data_disk(void)
{
	struct gadget g;

	return find_gadget(&g) ? NULL : g.data;
}

int air5_read_virtual(const char *name, size_t *bytes)
{
	struct gadget g;

	if (find_gadget(&g))
		return -1;
	if (!strcmp(name, "ipq.itb")) {
		if (read_fit(g.boot, 0, FIT_NAME, bytes) ||
		    !is_memory_region_available(AIR5_BUF, *bytes))
			return -1;
		memcpy((void *)AIR5_BUF, (void *)AIR5_FIT, *bytes);
		return 0;
	}
	if (strcmp(name, "boot.bin"))
		return -1;
	*bytes = g.boot->lba * 512;
	return transfer(g.boot, BACKUP);
}

int air5_restore(size_t bytes)
{
	struct gadget g;

	if (!air5_layout((const u8 *)AIR5_BUF, bytes) || find_gadget(&g) ||
	    !g.data || g.data->lba * 512 != bytes || !can_write(&g))
		return -1;
	return transfer(g.data, DATA_WRITE) ? -2 : 0;
}

/* A stock LUN is backed by /run. Boot the verified readback immediately;
 * power cycling the module discards this temporary FAT update.
 */
int air5_stock(size_t bytes)
{
	struct gadget g;
	u8 *disk = (void *)AIR5_FIT, *input = (void *)AIR5_BUF;
	size_t got;
	ulong blocks = STOCK_SIZE / 512;

	if (bytes > STOCK_MAX || !is_memory_region_available(AIR5_BUF, STOCK_SIZE))
		return -1;
	memcpy(disk, input, bytes);
	if (!air5_fit_ok(bytes) || find_gadget(&g) || !stock_disk(&g) ||
	    g.boot->block_read(g.boot->dev, 0, blocks, disk) != blocks ||
	    stock_replace(disk, input, bytes) || air5_scsi(g.boot, false) != 0)
		return -1;
	memcpy(input, disk, STOCK_SIZE);
	if (transfer(g.boot, STOCK_WRITE) ||
	    read_fit(g.boot, 0, FIT_NAME, &got) || got != bytes ||
	    memcmp(disk, input + STOCK_DATA, bytes) || !air5_fit_ok(got))
		return -2;
	boot_source = "internal";
	return 0;
}

int air5_prepare_internal(bool boot)
{
	struct gadget g;
	size_t bytes;
	int attempt;

	for (attempt = 0; attempt < 2; attempt++) {
		if (find_gadget(&g))
			return -1;
		if (read_fit(g.boot, 0, FIT_NAME, &bytes)) {
			puts("Air 5: LUN0 FAT read failed\n");
		} else if (!air5_fit_ok(bytes)) {
			printf("Air 5: LUN0 FIT rejected (%zu bytes)\n", bytes);
		} else {
			printf("Air 5: LUN0 FIT verified (%zu bytes), LUN1 %s\n",
			       bytes, g.data ? "present" : "absent");
			boot_source = boot ? "internal" : NULL;
			return 0;
		}
		if (!attempt)
			mdelay(2000);
	}
	return -1;
}

static int do_air5(cmd_tbl_t *cmd, int flag, int argc, char *const argv[])
{
	if (!air5_board())
		return CMD_RET_FAILURE;
	if (!air5_prepare_external())
		air5_boot_prepared();
	puts("Air 5: falling back to SDX55 LUN0\n");
	if (!air5_prepare_internal(true))
		air5_boot_prepared();
	puts("Air 5: no bootable FIT, entering recovery\n");
	return CMD_RET_FAILURE;
}

U_BOOT_CMD(bootipq_usb, 1, 0, do_air5, "Boot Air 5 from external USB or SDX55 FAT", "");
