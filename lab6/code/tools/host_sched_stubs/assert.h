#ifndef HOST_ASSERT_H
#define HOST_ASSERT_H
#include <stdlib.h>
#define assert(test) do { if (!(test)) abort(); } while (0)
#endif
