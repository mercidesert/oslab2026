#ifndef HOST_DEFAULT_SCHED_H
#define HOST_DEFAULT_SCHED_H
#include <sched.h>
extern struct sched_class fifo_sched_class;
extern struct sched_class sjf_sched_class;
extern struct sched_class cfs_sched_class;
#endif
