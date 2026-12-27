// SPDX-License-Identifier: GPL-2.0
/* Optional test using the owner's original raw backup and an IPQ FIT. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../u-boot-2016/failsafe/modules/air5_stock.h"

static unsigned char image[STOCK_SIZE], fit[STOCK_MAX];

int main(int argc, char **argv)
{
	assert(argc == 4);
	FILE *f = fopen(argv[1], "rb");
	assert(f && fread(image, 1, sizeof(image), f) == sizeof(image));
	assert(fgetc(f) == EOF);
	fclose(f);
	assert(stock_length(image));
	assert(stock_replace(image, fit, STOCK_MAX + 1));
	image[512 + 20] ^= 1;
	assert(!stock_length(image));
	image[512 + 20] ^= 1;
	image[STOCK_ROOT + 96] = 'X';
	assert(!stock_length(image));
	image[STOCK_ROOT + 96] = 0;
	f = fopen(argv[2], "rb");
	assert(f);
	unsigned n = fread(fit, 1, sizeof(fit), f);
	assert(fgetc(f) == EOF);
	fclose(f);
	assert(!stock_replace(image, fit, n));
	assert(stock_length(image) == n);
	assert(!memcmp(image + STOCK_DATA, fit, n));
	f = fopen(argv[3], "wbx");
	assert(f && fwrite(image, 1, sizeof(image), f) == sizeof(image));
	assert(!fclose(f));
}
