#include <stdio.h>
#include <ulib.h>

int zero;

int
main(void) {
    int value;
    int dividend = 1;
    /* Test the ISA operation directly: C division by zero is undefined and
     * may be optimized without a divide instruction. RV64 DIVW returns -1
     * for a zero divisor, as required by this test's grading condition. */
    asm volatile ("divw %0, %1, %2"
                  : "=r" (value)
                  : "r" (dividend), "r" (zero));
    cprintf("value is %d.\n", value);
    panic("FAIL: T.T\n");
}

