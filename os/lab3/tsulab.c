
#include <linux/init.h>
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/utsname.h>
#include <linux/mm.h>
#include <linux/sysinfo.h>

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Maxim");
MODULE_DESCRIPTION("TSU lab: system information via /proc");
MODULE_VERSION("1.0");

#define PROC_NAME "tsulab"

static struct proc_dir_entry *tsulab_entry;

static int tsulab_show(struct seq_file *m, void *v)
{
    struct sysinfo info;

    si_meminfo(&info);

    seq_puts(m, "TSU Linux Kernel Module\n");

    seq_printf(m, "Kernel version: %s\n",
               init_uts_ns.name.release);

    seq_printf(m, "System uptime: %llu seconds\n",
               (unsigned long long)ktime_get_boottime_seconds());

    seq_printf(m, "Free memory: %lu kB\n",
               (info.freeram * PAGE_SIZE) / 1024);

    return 0;
}

static int tsulab_open(struct inode *inode, struct file *file)
{
    return single_open(file, tsulab_show, NULL);
}

static const struct proc_ops tsulab_ops = {
    .proc_open    = tsulab_open,
    .proc_read    = seq_read,
    .proc_lseek   = seq_lseek,
    .proc_release = single_release,
};

static int __init tsulab_init(void)
{
    tsulab_entry = proc_create(PROC_NAME, 0444, NULL,
                               &tsulab_ops);

    if (!tsulab_entry) {
        pr_err("tsulab: failed to create /proc/%s\n", PROC_NAME);
        return -ENOMEM;
    }

    pr_info("tsulab: /proc/%s created\n", PROC_NAME);
    return 0;
}

static void __exit tsulab_exit(void)
{
    proc_remove(tsulab_entry);
    pr_info("tsulab: /proc/%s removed\n", PROC_NAME);
}

module_init(tsulab_init);
module_exit(tsulab_exit);

