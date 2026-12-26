#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <default_sched.h>
#include <proc.h>

static void proc_init(struct proc_struct *p, uint32_t priority) {
    memset(p, 0, sizeof(*p));
    list_init(&p->run_link);
    p->lab6_priority = priority;
}

static void test_fifo(void) {
    struct run_queue rq;
    struct proc_struct a, b;
    fifo_sched_class.init(&rq); proc_init(&a, 1); proc_init(&b, 1);
    fifo_sched_class.enqueue(&rq, &a); fifo_sched_class.enqueue(&rq, &b);
    assert(fifo_sched_class.pick_next(&rq) == &a);
    fifo_sched_class.dequeue(&rq, &a);
    assert(fifo_sched_class.pick_next(&rq) == &b);
    fifo_sched_class.dequeue(&rq, &b);
    assert(rq.proc_num == 0 && fifo_sched_class.pick_next(&rq) == NULL);
    puts("FIFO order/empty queue: PASS");
}

static void test_sjf(void) {
    struct run_queue rq;
    struct proc_struct a, b;
    sjf_sched_class.init(&rq); proc_init(&a, 1); proc_init(&b, 1);
    a.lab6_burst_estimate = 8; b.lab6_burst_estimate = 2;
    sjf_sched_class.enqueue(&rq, &a); sjf_sched_class.enqueue(&rq, &b);
    assert(sjf_sched_class.pick_next(&rq) == &b);
    sjf_sched_class.dequeue(&rq, &b); sjf_sched_class.dequeue(&rq, &a);
    assert(rq.proc_num == 0);
    puts("SJF shortest estimate/stable queue: PASS");
}

static void test_cfs(void) {
    struct run_queue rq;
    struct proc_struct a, b, *current = NULL;
    unsigned long service_a = 0, service_b = 0, ticks;
    cfs_sched_class.init(&rq); proc_init(&a, 1); proc_init(&b, 2);
    a.lab6_vruntime_initialized = b.lab6_vruntime_initialized = true;
    cfs_sched_class.enqueue(&rq, &a); cfs_sched_class.enqueue(&rq, &b);
    for (ticks = 0; ticks < 6000; ticks++) {
        if (current == NULL) {
            current = cfs_sched_class.pick_next(&rq);
            assert(current != NULL);
            cfs_sched_class.dequeue(&rq, current);
        }
        cfs_sched_class.proc_tick(&rq, current);
        if (current == &a) service_a++; else service_b++;
        if (current->need_resched) {
            current->need_resched = false;
            cfs_sched_class.enqueue(&rq, current);
            current = NULL;
        }
    }
    assert(service_a > 0 && service_b > 0);
    assert(service_b > service_a * 19 / 10 && service_b < service_a * 21 / 10);
    printf("CFS weighted service (priority 1:2): %lu:%lu, ratio %.3f: PASS\n",
           service_a, service_b, (double)service_b / (double)service_a);
}

int main(void) {
    test_fifo(); test_sjf(); test_cfs();
    return 0;
}
