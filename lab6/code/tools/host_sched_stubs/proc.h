#ifndef HOST_PROC_H
#define HOST_PROC_H
#include <defs.h>
#include <list.h>
#include <sched.h>
struct proc_struct {
    struct run_queue *rq;
    list_entry_t run_link;
    int time_slice;
    bool need_resched;
    uint32_t lab6_priority;
    uint64_t lab6_vruntime;
    bool lab6_vruntime_initialized;
    uint32_t lab6_burst_estimate;
    uint32_t lab6_burst_ticks;
};
#define le2proc(le, member) ((struct proc_struct *)((char *)(le) - offsetof(struct proc_struct, member)))
#endif
