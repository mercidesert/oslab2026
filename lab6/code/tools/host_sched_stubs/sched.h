#ifndef HOST_SCHED_H
#define HOST_SCHED_H
#include <defs.h>
#include <list.h>
struct proc_struct;
struct run_queue;
struct sched_class {
    const char *name;
    void (*init)(struct run_queue *);
    void (*enqueue)(struct run_queue *, struct proc_struct *);
    void (*dequeue)(struct run_queue *, struct proc_struct *);
    struct proc_struct *(*pick_next)(struct run_queue *);
    void (*proc_tick)(struct run_queue *, struct proc_struct *);
};
struct run_queue {
    list_entry_t run_list;
    unsigned int proc_num;
    int max_time_slice;
    skew_heap_entry_t *lab6_run_pool;
    uint64_t min_vruntime;
};
#endif
