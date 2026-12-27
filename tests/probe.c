// SPDX-License-Identifier: GPL-2.0
/* User-mode harness: U-Boot's own partition and FAT objects, file-backed sectors. */
#include <common.h>
#include <part.h>
#include <air5.h>
#include <fat.h>
static block_dev_desc_t disk;
block_dev_desc_t *usb_stor_get_dev(int n) { return n == 0 ? &disk : NULL; }
block_dev_desc_t *mmc_get_dev(int n) { return NULL; }
int mmc_select_hwpart(int n, int p) { return -1; }
extern int open(const char *, int, ...);
extern int read(int, void *, unsigned);
extern long long lseek(int, long long, int);
extern int write(int, const void *, unsigned);
static int fd;
static ulong sectors(int dev, lbaint_t first, lbaint_t count, void *buf)
{
    long long off = (long long)first * 512;
    if (lseek(fd, off, 0) != off || read(fd, buf, count*512) != count*512) return 0;
    return count;
}
static unsigned char bytes[40*1024*1024] __attribute__((aligned(128),section(".stage")));
int main(int argc, char **argv)
{
    disk_partition_t info;
    block_dev_desc_t *desc;
    loff_t size=0, got=0;
    int part;
    if (argc != 4 || (fd=open(argv[1],0)) < 0) return 1;
    if (*argv[2]=='-') {
        got=read(fd,bytes,sizeof(bytes));
        goto loaded;
    }
    disk.if_type=IF_TYPE_USB; disk.blksz=512; disk.log2blksz=9;
    disk.type=DEV_TYPE_HARDDISK; disk.lba=lseek(fd,0,2)/512; disk.block_read=sectors;
    init_part(&disk);
    part=get_device_and_partition("usb",argv[2],&desc,&info,1);
    if (part<0 || fat_set_blk_dev(desc,&info)) return 2;
    if (fat_size(argv[3],&size) || size<1 || size>sizeof(bytes)) return 3;
    if (fat_read_file(argv[3],bytes,0,size,&got) || got!=size) return 4;
    printf("part=%d start=%lu size=%lu read=%lu\n",part,(ulong)info.start,(ulong)size,(ulong)got);
loaded:
    if (!air5_fit_ok(got)) return 12;
    bytes[8192]^=1;
    if (air5_fit_ok(got)) return 13;
    bytes[8192]^=1;
    printf("Valid FIT accepted and corrupted FIT rejected.\n");
    return write(3,bytes,got)!=got ? 5 : 0;
}
