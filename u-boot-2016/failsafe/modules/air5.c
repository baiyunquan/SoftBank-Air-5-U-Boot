// SPDX-License-Identifier: GPL-2.0
#include <common.h>
#include <malloc.h>
#include <net/httpd.h>
#include <spi.h>
#include <spi_flash.h>
#include <asm/arch-qca-common/smem.h>
#include <u-boot/sha256.h>
#include <ipq_api.h>
#include <air5.h>
#include "air5_layout.h"

DECLARE_GLOBAL_DATA_PTR;
bool air5_transfer_busy;

bool air5_board(void)
{
	const char *model = fdt_getprop(gd->fdt_blob, 0, "model", NULL);

	return gd->bd->bi_arch_number == 0x08010008 && model &&
		!strcmp(model, "ipq807x-oppo_ckb01");
}

struct reply {
	bool owns_buffer;
	bool boot;
	char digest[65];
	char json[180];
};

static void digest(char *hex, size_t bytes)
{
	u8 hash[32];
	int i;

	sha256_csum_wd((void *)AIR5_BUF, bytes, hash, 65536);
	for (i = 0; i < sizeof(hash); i++)
		sprintf(hex + 2 * i, "%02x", hash[i]);
}

static int appsbl(bool write, size_t bytes)
{
	struct spi_flash *flash;
	qca_smem_flash_info_t *sfi = &qca_smem_flash_info;
	u32 start, count;
	const u8 *p = (void *)AIR5_BUF;
	u8 hash[32];
	int ret = -1;

	if (sfi->flash_type != SMEM_BOOT_SPI_FLASH ||
	    sfi->flash_block_size != 65536 ||
	    smem_getpart("0:APPSBL", &start, &count) ||
	    start != AIR5_APPSBL_OFF / 65536 || count != AIR5_APPSBL_SIZE / 65536 ||
	    !is_memory_region_available(AIR5_BUF, AIR5_APPSBL_SIZE))
		return -1;
	if (write) {
		if (!air5_package(p, bytes))
			return -1;
		sha256_csum_wd(p, bytes - sizeof(hash), hash, 65536);
		if (memcmp(hash, p + bytes - sizeof(hash), sizeof(hash)))
			return -1;
	}
	flash = spi_flash_probe(CONFIG_SF_DEFAULT_BUS, CONFIG_SF_DEFAULT_CS,
				CONFIG_SF_DEFAULT_SPEED, CONFIG_SF_DEFAULT_MODE);
	if (!flash)
		return -1;
	if (flash->jedec != 0xc86016 || flash->size != 0x400000 ||
	    !flash->erase_size || AIR5_APPSBL_OFF % flash->erase_size ||
	    AIR5_APPSBL_SIZE % flash->erase_size)
		goto done;
	if (!write) {
		ret = spi_flash_read(flash, AIR5_APPSBL_OFF, AIR5_APPSBL_SIZE, (void *)p);
		goto done;
	}
	ret = -2;
	if (spi_flash_erase(flash, AIR5_APPSBL_OFF, bytes) ||
	    spi_flash_write(flash, AIR5_APPSBL_OFF, bytes, p) ||
	    spi_flash_read(flash, AIR5_APPSBL_OFF, bytes, (void *)AIR5_FIT) ||
	    memcmp(p, (void *)AIR5_FIT, bytes))
		goto done;
	ret = 0;
done:
	spi_flash_free(flash);
	return ret;
}

static const char *action(struct httpd_request *req, struct httpd_response *resp,
			  struct reply *r)
{
	const char *op = req->urih->uri + strlen("/air5/");
	size_t n = req->form.values[0].size;
	int ret;

	if (air5_transfer_busy || air5_upload_busy())
		return "busy";
	if (!air5_board())
		return "board";
	if (req->method == HTTP_GET && !strcmp(op, "data.img")) {
		ret = air5_backup_chunk(httpd_find_header("X-Air5-Session"),
					httpd_find_header("X-Air5-Offset"), &n,
					&resp->info.digest);
		if (ret)
			return ret == -2 ? "read" : "session";
		resp->data = (void *)AIR5_FIT;
		resp->size = n;
		resp->info.content_type = "application/octet-stream";
		r->owns_buffer = air5_transfer_busy = true;
		return NULL;
	}
	/* Other operations can re-enumerate USB or overwrite the cached chunk. */
	air5_backup_cancel();
	printf("Air 5 [%lu ms]: %s\n", get_timer(0), op);
	if (req->method == HTTP_GET) {
		if (!strcmp(op, "appsbl.bin")) {
			n = AIR5_APPSBL_SIZE;
			if (appsbl(false, n))
				return "spi";
		} else if (!strcmp(op, "ipq.itb") || !strcmp(op, "boot.bin")) {
			if (air5_read_virtual(op, &n))
				return "read";
		} else {
			return "method";
		}
		digest(r->digest, n);
		resp->info.digest = r->digest;
		resp->data = (void *)AIR5_BUF;
		resp->size = n;
		resp->info.content_type = "application/octet-stream";
		r->owns_buffer = air5_transfer_busy = true;
		return NULL;
	}

	if (!strcmp(op, "backup")) {
		if (air5_backup_open(r->json, sizeof(r->json)))
			return "gadget";
	} else if (!strcmp(op, "scan")) {
		if (air5_scan(r->json, sizeof(r->json)))
			return "gadget";
	} else if (!strcmp(op, "ram")) {
		if (n > AIR5_FIT_MAX)
			return "fit";
		memcpy((void *)AIR5_FIT, (void *)AIR5_BUF, n);
		if (!air5_fit_ok(n))
			return "fit";
		r->boot = true;
	} else if (!strcmp(op, "internal") || !strcmp(op, "check")) {
		bool boot = !strcmp(op, "internal");

		if (air5_prepare_internal(boot))
			return "internal";
		r->boot = boot;
	} else if (!strcmp(op, "external")) {
		if (air5_prepare_external())
			return "external";
		r->boot = true;
	} else if (!strcmp(op, "restore") || !strcmp(op, "stock")) {
		digest(r->digest, n);
		if (strcasecmp(req->sha256, r->digest))
			return "checksum";
		if (!strcmp(op, "stock")) {
			ret = air5_stock(n);
			if (ret)
				return ret == -2 ? "write" : "stock";
			r->boot = true;
		} else {
			ret = air5_restore(n);
		}
		if (ret)
			return ret == -2 ? "write" : "layout";
	} else if (!strcmp(op, "update")) {
		ret = appsbl(true, n);
		if (ret)
			return ret == -2 ? "flash" : "package";
	} else {
		return "method";
	}
	if (r->boot)
		r->owns_buffer = air5_transfer_busy = true;
	return NULL;
}

static void handler(enum httpd_uri_handler_status status,
		    struct httpd_request *req, struct httpd_response *resp)
{
	struct reply *r = resp->session_data;
	const char *error;

	if (status == HTTP_CB_RESPONDING && r && r->owns_buffer) {
		r->owns_buffer = air5_transfer_busy = false;
		return;
	}
	if (status == HTTP_CB_CLOSED && r) {
		if (r->owns_buffer)
			air5_transfer_busy = false;
		if (r->boot)
			auto_action_pending = true;
		free(r);
		resp->session_data = NULL;
		return;
	}
	if (status != HTTP_CB_NEW)
		return;
	r = calloc(1, sizeof(*r));
	if (!r)
		return;
	resp->session_data = r;
	resp->status = HTTP_RESP_STD;
	resp->info.connection_close = 1;
	resp->info.code = 200;
	resp->info.content_type = "application/json";
	strcpy(r->json, "{\"ok\":true}");
	error = action(req, resp, r);
	if (error) {
		printf("Air 5 [%lu ms]: %s failed (%s)\n", get_timer(0),
		       req->urih->uri, error);
		resp->info.code = !strcmp(error, "busy") ? 503 : 400;
		snprintf(r->json, sizeof(r->json), "{\"ok\":false,\"error\":\"%s\"}", error);
	}
	if (!resp->data) {
		resp->data = r->json;
		resp->size = strlen(r->json);
	}
}

void air5_register_uri_handlers(struct httpd_instance *inst)
{
	static const char *const paths[] = {
		"/air5/internal", "/air5/check", "/air5/backup",
		"/air5/ram", "/air5/external", "/air5/scan", "/air5/ipq.itb",
		"/air5/boot.bin", "/air5/data.img", "/air5/restore",
		"/air5/appsbl.bin", "/air5/update", "/air5/stock"
	};
	int i;

	air5_backup_cancel();
	air5_transfer_busy = false;
	for (i = 0; i < ARRAY_SIZE(paths); i++)
		httpd_register_uri_handler(inst, paths[i], handler, NULL);
}
