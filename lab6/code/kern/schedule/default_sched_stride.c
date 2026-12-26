#include <defs.h>
#include <list.h>
#include <proc.h>
#include <assert.h>
#include <default_sched.h>
#include <stdio.h>

//lab6 function3 2512436
/* All live virtual times must fit in an interval shorter than 2^31.
 * Keep the largest step strictly below that half range. */
#define BIG_STRIDE 0x7FFFFFFFU

static int
proc_stride_comp_f(void *a, void *b)
{
    struct proc_struct *pa = le2proc(a, lab6_run_pool);
    struct proc_struct *pb = le2proc(b, lab6_run_pool);
    uint32_t diff = pa->lab6_stride - pb->lab6_stride;
    if (diff == 0) {
        return 0;
    }
    /* Unsigned arithmetic avoids signed overflow and out-of-range casts. */
    return diff < 0x80000000U ? 1 : -1;
}

static void
stride_init(struct run_queue *rq)
{
    list_init(&rq->run_list);
    rq->lab6_run_pool = NULL;
    rq->proc_num = 0;
    rq->max_time_slice = MAX_TIME_SLICE;
    rq->min_vruntime = 0;
}

static void
stride_enqueue(struct run_queue *rq, struct proc_struct *proc)
{
    assert(proc->rq == NULL);
    assert(proc->lab6_run_pool.parent == NULL);
    assert(proc->lab6_run_pool.left == NULL);
    assert(proc->lab6_run_pool.right == NULL);
    assert(rq->max_time_slice > 0);
    if (proc->time_slice <= 0 || proc->time_slice > rq->max_time_slice) {
        proc->time_slice = rq->max_time_slice;
    }
    rq->lab6_run_pool = skew_heap_insert(rq->lab6_run_pool,
                                       &proc->lab6_run_pool,
                                       proc_stride_comp_f);
    proc->rq = rq;
    rq->proc_num++;
}

static void
stride_dequeue(struct run_queue *rq, struct proc_struct *proc)
{
    assert(proc->rq == rq);
    assert(rq->proc_num > 0 && rq->lab6_run_pool != NULL);
    rq->lab6_run_pool = skew_heap_remove(rq->lab6_run_pool,
                                       &proc->lab6_run_pool,
                                       proc_stride_comp_f);
    skew_heap_init(&proc->lab6_run_pool);
    proc->rq = NULL;
    rq->proc_num--;
}

static struct proc_struct *
stride_pick_next(struct run_queue *rq)
{
    struct proc_struct *proc;
    uint32_t priority, step;
    if (rq->lab6_run_pool == NULL) {
        return NULL;
    }
    proc = le2proc(rq->lab6_run_pool, lab6_run_pool);
    priority = proc->lab6_priority == 0 ? 1 : proc->lab6_priority;
    step = BIG_STRIDE / priority;
    if (step == 0) {
        step = 1;
    }
    proc->lab6_stride += step;
    /* The framework MUST immediately dequeue this root before another
     * heap operation: changing its key temporarily breaks heap order. */
    return proc;
}

static void
stride_proc_tick(struct run_queue *rq, struct proc_struct *proc)
{
    (void)rq;
    if (proc->time_slice > 0) {
        proc->time_slice--;
    }
    if (proc->time_slice <= 0) {
        proc->need_resched = 1;
    }
}

struct sched_class stride_sched_class = {
    .name = "stride_scheduler",
    .init = stride_init,
    .enqueue = stride_enqueue,
    .dequeue = stride_dequeue,
    .pick_next = stride_pick_next,
    .proc_tick = stride_proc_tick,
};
