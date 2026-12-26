#include <defs.h>
#include <list.h>
#include <proc.h>
#include <assert.h>
#include <default_sched.h>

/* FIFO is non-preemptive: a running task leaves the CPU only when it blocks,
 * exits, or yields. The queue is stable, so equal-arrival tasks keep order. */
static void fifo_init(struct run_queue *rq) {
    list_init(&rq->run_list);
    rq->proc_num = 0;
    rq->max_time_slice = MAX_TIME_SLICE;
    rq->lab6_run_pool = NULL;
    rq->min_vruntime = 0;
}

static void fifo_enqueue(struct run_queue *rq, struct proc_struct *p) {
    assert(rq != NULL && p != NULL && p->rq == NULL);
    assert(list_empty(&p->run_link));
    list_add_before(&rq->run_list, &p->run_link);
    p->rq = rq;
    rq->proc_num++;
}

static void fifo_dequeue(struct run_queue *rq, struct proc_struct *p) {
    assert(rq != NULL && p != NULL && p->rq == rq && rq->proc_num > 0);
    list_del_init(&p->run_link);
    p->rq = NULL;
    rq->proc_num--;
}

static struct proc_struct *fifo_pick_next(struct run_queue *rq) {
    return list_empty(&rq->run_list) ? NULL : le2proc(list_next(&rq->run_list), run_link);
}

static void fifo_proc_tick(struct run_queue *rq, struct proc_struct *p) {
    (void)rq;
    (void)p;
}

struct sched_class fifo_sched_class = {
    .name = "FIFO_scheduler", .init = fifo_init, .enqueue = fifo_enqueue,
    .dequeue = fifo_dequeue, .pick_next = fifo_pick_next, .proc_tick = fifo_proc_tick,
};

/* SJF uses an exponentially smoothed estimate of the last CPU burst. It is
 * preemptible at MAX_TIME_SLICE boundaries and breaks ties by FIFO order. */
static void sjf_init(struct run_queue *rq) {
    list_init(&rq->run_list);
    rq->proc_num = 0;
    rq->max_time_slice = MAX_TIME_SLICE;
    rq->lab6_run_pool = NULL;
    rq->min_vruntime = 0;
}

static void sjf_enqueue(struct run_queue *rq, struct proc_struct *p) {
    list_entry_t *it;
    assert(rq != NULL && p != NULL && p->rq == NULL);
    assert(list_empty(&p->run_link) && rq->max_time_slice > 0);
    if (p->lab6_burst_ticks != 0) {
        uint64_t smoothed = (uint64_t)p->lab6_burst_estimate * 3 + p->lab6_burst_ticks;
        p->lab6_burst_estimate = (uint32_t)(smoothed / 4);
        if (p->lab6_burst_estimate == 0) p->lab6_burst_estimate = 1;
        p->lab6_burst_ticks = 0;
    }
    if (p->time_slice <= 0 || p->time_slice > rq->max_time_slice)
        p->time_slice = rq->max_time_slice;
    for (it = list_next(&rq->run_list); it != &rq->run_list; it = list_next(it)) {
        struct proc_struct *other = le2proc(it, run_link);
        if (p->lab6_burst_estimate < other->lab6_burst_estimate) break;
    }
    list_add_before(it, &p->run_link);
    p->rq = rq;
    rq->proc_num++;
}

static void sjf_dequeue(struct run_queue *rq, struct proc_struct *p) {
    assert(rq != NULL && p != NULL && p->rq == rq && rq->proc_num > 0);
    list_del_init(&p->run_link);
    p->rq = NULL;
    rq->proc_num--;
}

static struct proc_struct *sjf_pick_next(struct run_queue *rq) {
    return list_empty(&rq->run_list) ? NULL : le2proc(list_next(&rq->run_list), run_link);
}

static void sjf_proc_tick(struct run_queue *rq, struct proc_struct *p) {
    (void)rq;
    if (p->lab6_burst_ticks != ~0U) p->lab6_burst_ticks++;
    if (p->time_slice > 0) p->time_slice--;
    if (p->time_slice <= 0) p->need_resched = 1;
}

struct sched_class sjf_sched_class = {
    .name = "SJF_scheduler", .init = sjf_init, .enqueue = sjf_enqueue,
    .dequeue = sjf_dequeue, .pick_next = sjf_pick_next, .proc_tick = sjf_proc_tick,
};
