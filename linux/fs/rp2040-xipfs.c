// SPDX-License-Identifier: GPL-2.0
/* A single immutable executable embedded in RP2040 flash.
 * Real Linux VFS and NOMMU mappings; no block/MTD framework or code copy. */
#include <linux/fs.h>
#include <linux/init.h>
#include <linux/mm.h>
#include <linux/dcache.h>
#include <linux/kernel.h>
#include <linux/errno.h>
#include <linux/syscalls.h>
#include <asm/uaccess.h>

extern const unsigned char rp2040_xip_blob_start[];
extern const unsigned char rp2040_xip_blob_end[];
extern const unsigned char rp2040_xip_blob_limit[];

static size_t xip_size(void)
{
    return rp2040_xip_blob_end - rp2040_xip_blob_start;
}

static ssize_t xip_read(struct file *f, char __user *buf, size_t n, loff_t *pos)
{
    return simple_read_from_buffer(buf, n, pos, rp2040_xip_blob_start, xip_size());
}

static loff_t xip_seek(struct file *f, loff_t off, int whence)
{
    return fixed_size_llseek(f, off, whence, xip_size());
}

static unsigned xip_caps(struct file *f)
{
    /* MAP_PRIVATE is allowed to copy if requested writable; read/exec
     * can use the genuine directly addressable flash without copying. */
    return NOMMU_MAP_COPY | NOMMU_MAP_DIRECT | NOMMU_MAP_READ | NOMMU_MAP_EXEC;
}

static unsigned long xip_area(struct file *f, unsigned long addr,
                              unsigned long len, unsigned long pgoff,
                              unsigned long flags)
{
    unsigned long offset, span;
    span = rp2040_xip_blob_limit - rp2040_xip_blob_start;
    if (addr || !len || pgoff > (~0UL >> PAGE_SHIFT))
        return -EINVAL;
    offset = pgoff << PAGE_SHIFT;
    /* Require at least one actual file byte; rounding may include only
     * the explicit zero padding at the end of this immutable blob. */
    if (offset >= xip_size() || offset > span || len > span - offset)
        return -EINVAL;
    return (unsigned long)rp2040_xip_blob_start + offset;
}

static int xip_mmap(struct file *f, struct vm_area_struct *vma)
{
    unsigned long base = (unsigned long)rp2040_xip_blob_start;
    unsigned long limit = (unsigned long)rp2040_xip_blob_limit;
    if (!(vma->vm_flags & (VM_SHARED | VM_MAYSHARE)) ||
        (vma->vm_flags & VM_WRITE))
        return -ENOSYS;
    if (vma->vm_pgoff > (~0UL >> PAGE_SHIFT) ||
        vma->vm_start < base || vma->vm_end < vma->vm_start ||
        vma->vm_end > limit ||
        vma->vm_start - base != (vma->vm_pgoff << PAGE_SHIFT))
        return -EINVAL;
    return 0;
}

static const struct file_operations xip_fops = {
    .llseek = xip_seek,
    .read = xip_read,
    .mmap = xip_mmap,
    .get_unmapped_area = xip_area,
    .mmap_capabilities = xip_caps,
};

static struct tree_descr xip_files[] = {
    { NULL, NULL, 0 },
    { NULL, NULL, 0 }, /* simple_fill_super root inode 1 */
    { CONFIG_RP2040_XIPFS_NAME, &xip_fops, 0555 },
    { "", NULL, 0 }
};

static int xip_fill_super(struct super_block *sb, void *unused, int silent)
{
    struct qstr name = QSTR_INIT(CONFIG_RP2040_XIPFS_NAME,
                              sizeof(CONFIG_RP2040_XIPFS_NAME)-1);
    struct dentry *d;
    int ret;
    ret = simple_fill_super(sb, 0x52505849, xip_files);
    if (ret)
        return ret;
    d = d_hash_and_lookup(sb->s_root, &name);
    if (IS_ERR(d))
        return PTR_ERR(d);
    if (!d || !d_inode(d)) {
        dput(d);
        return -EIO;
    }
    i_size_write(d_inode(d), xip_size());
    if (!strcmp(CONFIG_RP2040_XIPFS_NAME, "busybox")) {
        /* Actual hardlinks share one inode and one NOMMU XIP region.
         * Separate inodes mapping the same physical flash would overlap. */
        static const char * const aliases[] = { "hush", "sh" };
        struct inode *inode = d_inode(d);
        unsigned int i;
        for (i = 0; i < ARRAY_SIZE(aliases); i++) {
            struct dentry *alias = d_alloc_name(sb->s_root, aliases[i]);
            if (!alias) {
                dput(d);
                return -ENOMEM;
            }
            ihold(inode);
            inc_nlink(inode);
            d_add(alias, inode); /* pin like simple_fill_super entries */
        }
    }
    dput(d);
    sb->s_flags |= MS_RDONLY;
    return 0;
}

static struct dentry *xip_mount(struct file_system_type *type, int flags,
                               const char *name, void *data)
{
    return mount_nodev(type, flags | MS_RDONLY, data, xip_fill_super);
}

static struct file_system_type xip_type = {
    .name = "rp2040-xipfs",
    .mount = xip_mount,
    .kill_sb = kill_litter_super,
};

static int __init xip_init(void)
{
    unsigned long start = (unsigned long)rp2040_xip_blob_start;
    unsigned long limit = (unsigned long)rp2040_xip_blob_limit;
    if (start < 0x10000000UL || limit > 0x10200000UL ||
        start >= limit || (start & (PAGE_SIZE - 1)) ||
        (limit & (PAGE_SIZE - 1)) || xip_size() < 64)
        return -EINVAL;
    pr_info("RP2040 XIPFS: %lu-byte immutable executable in flash at 0x%08lx\n",
            (unsigned long)xip_size(), start);
    return register_filesystem(&xip_type);
}
fs_initcall(xip_init);

/* PID1's original tiny recovery shell remains intact. Mount only this
 * immutable embedded filesystem after the true initramfs exists. */
static int __init xip_mount_recovery(void)
{
    mm_segment_t oldfs = get_fs();
    long ret;
    set_fs(KERNEL_DS);
    ret = sys_mkdir((const char __user *)"/xip", 0555);
    if (!ret || ret == -EEXIST)
        ret = sys_mount((char __user *)"rp2040-xipfs", (char __user *)"/xip",
                        (char __user *)"rp2040-xipfs", MS_RDONLY, NULL);
    if (!ret && !strcmp(CONFIG_RP2040_XIPFS_NAME, "busybox")) {
        /* Direct Hush as PID1: mount proc here because the tiny rescue
         * init is not executed. Bind the same readonly directory over
         * /bin; if either operation fails, its original /bin/sh remains
         * the genuine tiny V5 recovery shell for rdinit=/bin/sh. */
        ret = sys_mount((char __user *)"proc", (char __user *)"/proc",
                        (char __user *)"proc", 0, NULL);
        if (ret == -EBUSY)
            ret = 0;
        if (!ret)
            ret = sys_mount((char __user *)"/xip", (char __user *)"/bin",
                            NULL, MS_BIND, NULL);
    }
    set_fs(oldfs);
    if (ret)
        pr_warn("RP2040 XIPFS: default shell setup failed %ld; recovery /bin/sh retained\n", ret);
    else
        pr_info("RP2040 XIPFS: mounted immutable executable filesystem\n");
    return ret;
}
late_initcall(xip_mount_recovery);
