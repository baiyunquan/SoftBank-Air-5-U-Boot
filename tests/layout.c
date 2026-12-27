// SPDX-License-Identifier: GPL-2.0
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../u-boot-2016/failsafe/modules/air5_layout.h"

static unsigned char image[AIR5_HEADER];

static void put32(unsigned char *p, unsigned int x)
{
	for (int i = 0; i < 4; ++i)
		p[i] = x >> (8 * i);
}

static void fixture(unsigned int mib, unsigned int log)
{
	unsigned int bytes = mib << 20;
	unsigned char *pt = image + 446, *sb = image + AIR5_SB;

	memset(image, 0, sizeof(image));
	image[510] = 0x55;
	image[511] = 0xaa;
	pt[4] = pt[20] = 0x83;
	put32(pt + 8, 2048);
	put32(pt + 12, 2048);
	put32(pt + 24, 4096);
	put32(pt + 28, bytes / 512 - 4096);
	sb[56] = 0x53;
	sb[57] = 0xef;
	put32(sb + 4, ((mib - 2) << 20) >> (10 + log));
	put32(sb + 24, log);
	memcpy(sb + 120, "AIR5ROOT", 9);
	assert(air5_layout(image, bytes));
	assert(!air5_layout(image, bytes - 512));
	assert(!air5_layout(image, 0));
	int offsets[] = {450, 454, 458, 466, 470, 474, 482, 498, 510,
			 AIR5_SB + 4, AIR5_SB + 56, AIR5_SB + 120};
	for (unsigned i = 0; i < sizeof(offsets) / sizeof(*offsets); ++i) {
		image[offsets[i]] ^= 1;
		assert(!air5_layout(image, bytes));
		image[offsets[i]] ^= 1;
	}
}

int main(int argc, char **argv)
{
	fixture(110, 2);
	fixture(140, 0);
	for (int i = 1; i < argc; i++) {
		FILE *f = fopen(argv[i], "rb");
		assert(f);
		assert(!fseek(f, 0, SEEK_END));
		long n = ftell(f);
		rewind(f);
		size_t len = fread(image, 1, sizeof(image), f);
		fclose(f);
		if (i == 1) {
			assert(n == AIR5_APPSBL_SIZE && len == n && air5_package(image, len));
			assert(!air5_package(image, len - 1));
			image[len - 48] ^= 1;
			assert(!air5_package(image, len));
		} else {
			assert(len == sizeof(image) && air5_layout(image, n));
		}
	}
	puts("APPSBL and AIR5ROOT layout checks passed");
}
