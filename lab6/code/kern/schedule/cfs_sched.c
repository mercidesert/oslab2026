#include <defs.h>
#include <list.h>
#include <proc.h>
#include <assert.h>
#include <default_sched.h>

#define CFS_NICE_0_LOAD 1024U
#define CFS_TARGET_LATENCY 20U
#define CFS_MIN_GRANULARITY 1U

static uint32_t cfs_weight(struct proc_struct *p) {
    return p->lab6_priority == 0 ? 1 : p->lab6_priority;
}

static uint64_t cfs_total_weight(struct run_queue *rq, struct proc_struct *running) {
    list_entry_t *it;
    uint64_t total = running == NULL ? 0 : cfs_weight(running);
    for (it = list_next(&rq->run_list); it != &rq->run_list; it = list_next(it))
        total += cfs_weight(le2proc(it, run_link));
    return total;
}

static void cfs_init(struct run_queue *rq) {
    list_init(&rq->run_list);
    rq->proc_num = 0;
    rq->max_time_slice = MAX_TIME_SLICE;
    rq->lab6_run_pool = NULL;
    rq->min_vruntime = 0;
}

static void cfs_enqueue(struct run_queue *rq, struct proc_struct *p) {
    list_entry_t *it;
    assert(rq != NULL && p != NULL && p->rq == NULL);
    assert(list_empty(&p->run_link));
    if (!p->lab6_vruntime_initialized) {
        p->lab6_vruntime = rq->min_vruntime;
        p->lab6_vruntime_initialized = 1;
    }
    for (it = list_next(&rq->run_list); it != &rq->run_list; it = list_next(it)) {
        struct proc_struct *other = le2proc(it, run_link);
        if ((int64_t)(p->lab6_vruntime - other->lab6_vruntime) < 0) break;
    }
    list_add_before(it, &p->run_link);
    p->rq = rq;
    rq->proc_num++;
    {
        uint64_t total = cfs_total_weight(rq, NULL);
        uint64_t slice = (uint64_t)CFS_TARGET_LATENCY * cfs_weight(p) / total;
        if (slice < CFS_MIN_GRANULARITY) slice = CFS_MIN_GRANULARITY;
        p->time_slice = (int)slice;
    }
}

static void cfs_dequeue(struct run_queue *rq, struct proc_struct *p) {
    assert(rq != NULL && p != NULL && p->rq == rq && rq->proc_num > 0);
    list_del_init(&p->run_link);
    p->rq = NULL;
    rq->proc_num--;
}

static struct proc_struct *cfs_pick_next(struct run_queue *rq) {
    struct proc_struct *p;
    uint64_t total, slice;
    if (list_empty(&rq->run_list)) return NULL;
    p = le2proc(list_next(&rq->run_list), run_link);
    if ((int64_t)(p->lab6_vruntime - rq->min_vruntime) > 0)
        rq->min_vruntime = p->lab6_vruntime;
    total = cfs_total_weight(rq, NULL);
    slice = (uint64_t)CFS_TARGET_LATENCY * cfs_weight(p) / total;
    if (slice < CFS_MIN_GRANULARITY) slice = CFS_MIN_GRANULARITY;
    p->time_slice = (int)slice;
    return p;
}

static void cfs_proc_tick(struct run_queue *rq, struct proc_struct *p) {
    uint32_t delta = CFS_NICE_0_LOAD / cfs_weight(p);
    (void)rq;
    if (delta == 0) delta = 1;
    p->lab6_vruntime += delta;
    if (p->time_slice > 0) p->time_slice--;
    if (p->time_slice <= 0) p->need_resched = 1;
}

struct sched_class cfs_sched_class = {
    .name = "CFS_scheduler", .init = cfs_init, .enqueue = cfs_enqueue,
    .dequeue = cfs_dequeue, .pick_next = cfs_pick_next, .proc_tick = cfs_proc_tick,
};
