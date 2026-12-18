// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
#include <linux/workqueue.h>
#include <linux/delay.h>
#include <linux/random.h>

#define WORKS 4     /* число работ */
#define ACTIVE 2    /* сколько работ может идти одновременно */

struct lab_work {
	struct work_struct work;
	unsigned int id;
	unsigned int stages;
	unsigned int completed;
};

static struct workqueue_struct *queue;
static struct lab_work items[WORKS];  /* статическая память живёт до выгрузки */
static bool stop;                     /* признак отмены */

static void lab_work_handler(struct work_struct *work)
{
	struct lab_work *item = container_of(work, struct lab_work, work);
	unsigned int stage;

	for (stage = 0; stage < item->stages; ++stage) {
		if (READ_ONCE(stop))
			return;
		pr_info("work %u: stage %u/%u\n", item->id, stage + 1, item->stages);
		msleep(1000);  /* засыпает, CPU не занимает */
		item->completed = stage + 1;
	}
}

static int __init wq_lab_init(void)
{
	unsigned int i;

	queue = alloc_workqueue("wq_lab_queue", WQ_UNBOUND, ACTIVE);
	if (!queue)
		return -ENOMEM;

	for (i = 0; i < WORKS; ++i) {
		items[i].id = i + 1;
		items[i].stages = 3 + get_random_u32() % 4;  /* 3..6 этапов */
		INIT_WORK(&items[i].work, lab_work_handler);
		queue_work(queue, &items[i].work);
	}
	pr_info("wq_lab: %d works queued\n", WORKS);
	return 0;  /* не ждём окончания работ */
}

static void __exit wq_lab_exit(void)
{
	unsigned int i;

	WRITE_ONCE(stop, true);  /* работающие остановятся между этапами */
	for (i = 0; i < WORKS; ++i) {
		/* true — работа ещё не стартовала и снята с очереди */
		bool was_pending = cancel_work_sync(&items[i].work);

		if (was_pending)
			pr_info("work %u: cancelled before start\n", items[i].id);
		else if (items[i].completed == items[i].stages)
			pr_info("work %u: finished (%u/%u stages)\n",
				items[i].id, items[i].completed, items[i].stages);
		else
			pr_info("work %u: cancelled (%u/%u stages)\n",
				items[i].id, items[i].completed, items[i].stages);
	}
	flush_workqueue(queue);
	destroy_workqueue(queue);
	pr_info("wq_lab: all works finished or cancelled, queue destroyed\n");
}

module_init(wq_lab_init);
module_exit(wq_lab_exit);
MODULE_LICENSE("GPL");
