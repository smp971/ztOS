// SPDX-License-Identifier: GPL-2.0-only
/* Read-only view of the always-on ACPM SRAM; no clock or register writes. */
#include <linux/fs.h>
#include <linux/io.h>
#include <linux/miscdevice.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/slab.h>
#include <linux/sysfs.h>
#include <linux/uaccess.h>

static void __iomem *acpm, *pmu;
static ssize_t audit_read(struct file *file, char __user *user, size_t count, loff_t *offset)
{
 void *buffer;
 if (*offset < 0) return -EINVAL;
 if (*offset >= 0x10000) return 0;
 count = min_t(size_t, count, 0x10000 - *offset);
 count = min_t(size_t, count, 4096);
 buffer = kmalloc(count, GFP_KERNEL);
 if (!buffer) return -ENOMEM;
 memcpy_fromio(buffer, acpm + *offset, count);
 if (copy_to_user(user, buffer, count)) { kfree(buffer); return -EFAULT; }
 kfree(buffer); *offset += count;
 return count;
}
static const struct file_operations audit_ops = {
 .owner = THIS_MODULE, .read = audit_read, .llseek = default_llseek,
};
static struct miscdevice audit_device = {
 .minor = MISC_DYNAMIC_MINOR, .name = "crown-sleep-audit",
 .fops = &audit_ops, .mode = 0400,
};
static int get_state(char *buffer, const struct kernel_param *unused)
{
 return sysfs_emit(buffer,
  "gate=%u requests=%#x sleep_ap=%u,%u sleep_mif=%u,%u dfd=%#x wake=%#x eint_mask=%#x\n",
  readl(acpm + 0xf95c), (readl(acpm + 0xf8ac) >> 16) & 255,
  readl(acpm + 0xf968), readl(acpm + 0xf96c),
  readl(acpm + 0xf978), readl(acpm + 0xf97c),
  readl(pmu + 0x500), readl(pmu + 0x600), readl(pmu + 0x60c));
}
static const struct kernel_param_ops state_ops = { .get = get_state };
module_param_cb(state, &state_ops, NULL, 0400);
static int __init audit_init(void)
{
 int ret;
 if (!of_machine_is_compatible("samsung,crownlte")) return -ENODEV;
 acpm = ioremap(0x02040000, 0x10000);
 pmu = ioremap(0x14060000, 0x8000);
 if (!acpm || !pmu) { ret = -ENOMEM; goto fail; }
 ret = misc_register(&audit_device);
 if (!ret) return 0;
fail:
 if (acpm) iounmap(acpm);
 if (pmu) iounmap(pmu);
 return ret;
}
static void __exit audit_exit(void)
{
 misc_deregister(&audit_device); iounmap(pmu); iounmap(acpm);
}
module_init(audit_init); module_exit(audit_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Crown read-only ACPM layout and suspend counter audit");
