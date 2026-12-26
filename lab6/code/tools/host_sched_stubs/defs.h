#ifndef HOST_DEFS_H
#define HOST_DEFS_H
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#define NULL ((void *)0)
#define MAX_TIME_SLICE 5
typedef struct { void *parent, *left, *right; } skew_heap_entry_t;
#endif
