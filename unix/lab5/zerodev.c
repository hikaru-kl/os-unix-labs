#include <linux/module.h>
#include <linux/blkdev.h>
#include <linux/blk-mq.h>
#include <linux/highmem.h>

#define DEV_NAME "zerodev"
#define DEV_SECTORS (1 << 21)

static int major;
static struct gendisk *disk;
static struct blk_mq_tag_set tag_set;

static blk_status_t zero_queue_rq(struct blk_mq_hw_ctx *hctx,
				  const struct blk_mq_queue_data *bd)
{
	struct request *rq = bd->rq;
	struct req_iterator iter;
	struct bio_vec bv;

	blk_mq_start_request(rq);

	if (req_op(rq) != REQ_OP_READ) {
		blk_mq_end_request(rq, BLK_STS_NOTSUPP);
		return BLK_STS_OK;
	}

	rq_for_each_segment(bv, rq, iter)
		memzero_page(bv.bv_page, bv.bv_offset, bv.bv_len);

	blk_mq_end_request(rq, BLK_STS_OK);
	return BLK_STS_OK;
}

static const struct blk_mq_ops zero_mq_ops = {
	.queue_rq = zero_queue_rq,
};

static const struct block_device_operations zero_fops = {
	.owner = THIS_MODULE,
};

static int __init zero_init(void)
{
	int ret;

	major = register_blkdev(0, DEV_NAME);
	if (major < 0)
		return major;

	tag_set.ops = &zero_mq_ops;
	tag_set.nr_hw_queues = 1;
	tag_set.queue_depth = 128;
	tag_set.numa_node = NUMA_NO_NODE;
	tag_set.flags = 0;
	ret = blk_mq_alloc_tag_set(&tag_set);
	if (ret)
		goto err_blkdev;

	disk = blk_mq_alloc_disk(&tag_set, NULL, NULL);
	if (IS_ERR(disk)) {
		ret = PTR_ERR(disk);
		goto err_tagset;
	}

	disk->major = major;
	disk->first_minor = 0;
	disk->minors = 1;
	disk->fops = &zero_fops;
	strcpy(disk->disk_name, DEV_NAME);
	set_capacity(disk, DEV_SECTORS);
	set_disk_ro(disk, 1);

	ret = add_disk(disk);
	if (ret)
		goto err_disk;
	return 0;

err_disk:
	put_disk(disk);
err_tagset:
	blk_mq_free_tag_set(&tag_set);
err_blkdev:
	unregister_blkdev(major, DEV_NAME);
	return ret;
}

static void __exit zero_exit(void)
{
	del_gendisk(disk);
	put_disk(disk);
	blk_mq_free_tag_set(&tag_set);
	unregister_blkdev(major, DEV_NAME);
}

module_init(zero_init);
module_exit(zero_exit);
MODULE_DESCRIPTION("Zero block device");
MODULE_LICENSE("GPL");
