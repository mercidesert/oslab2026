#include <defs.h>
#include <unistd.h>
#include <proc.h>
#include <syscall.h>
#include <trap.h>
#include <stdio.h>
#include <error.h>
#include <pmm.h>
#include <vmm.h>
#include <clock.h>

static int
sys_exit(uint64_t arg[])
{
    return do_exit((int)arg[0]);
}

static int
sys_fork(uint64_t arg[])
{
    struct trapframe *tf = current->tf;
    (void)arg;
    /* stack == 0 means "kernel thread" in copy_thread; a normal fork must
     * pass the parent's user stack pointer so the child returns to U mode. */
    return do_fork(0, tf->gpr.sp, tf);
}

static int
sys_wait(uint64_t arg[])
{
    return do_wait((int)arg[0], (int *)arg[1]);
}

static int
sys_exec(uint64_t arg[])
{
    /* kernel_execve() must pass:
     *   a0 = SYS_exec, a1 = name, a2 = len, a3 = binary, a4 = size */
    return do_execve((const char *)arg[0], (size_t)arg[1],
                     (unsigned char *)arg[2], (size_t)arg[3]);
}

static int
sys_yield(uint64_t arg[])
{
    (void)arg;
    return do_yield();
}

static int
sys_kill(uint64_t arg[])
{
    return do_kill((int)arg[0]);
}

static int
sys_getpid(uint64_t arg[])
{
    (void)arg;
    return current->pid;
}

static int
sys_putc(uint64_t arg[])
{
    cputchar((int)arg[0]);
    return 0;
}

/* lab5 integration: 2512130. Print actual user mappings, not a test string. */
static int
sys_pgdir(uint64_t arg[])
{
    (void)arg;
    if (current->mm == NULL) return 0;
    list_entry_t *head = &current->mm->mmap_list;
    for (list_entry_t *le = list_next(head); le != head; le = list_next(le)) {
        struct vma_struct *vma = le2vma(le, list_link);
        cprintf("VMA [%016lx, %016lx) flags %x\n", vma->vm_start, vma->vm_end, vma->vm_flags);
        for (uintptr_t va = vma->vm_start; va < vma->vm_end; va += PGSIZE) {
            pte_t *pte = get_pte(current->mm->pgdir, va, 0);
            if (pte != NULL && (*pte & PTE_V))
                cprintf("  VA %016lx -> PA %016lx perm %03lx\n", va, PTE_ADDR(*pte), *pte & 0x3ff);
        }
    }
    return 0;
}

/* lab6 integration 2512130: one tick is 10 ms with the course timer. */
static int sys_gettime(uint64_t arg[])
{
    (void)arg;
    return (int)((uint64_t)ticks * 10ULL);
}

static int sys_lab6_set_priority(uint64_t arg[])
{
    lab6_set_priority((uint32_t)arg[0]);
    return 0;
}

static int (*syscalls[])(uint64_t arg[]) = {
    [SYS_exit]   = sys_exit,
    [SYS_fork]   = sys_fork,
    [SYS_wait]   = sys_wait,
    [SYS_exec]   = sys_exec,
    [SYS_yield]  = sys_yield,
    [SYS_kill]   = sys_kill,
    [SYS_getpid] = sys_getpid,
    [SYS_putc]   = sys_putc,
    [SYS_pgdir]  = sys_pgdir,
    [SYS_gettime] = sys_gettime,
    [SYS_lab6_set_priority] = sys_lab6_set_priority,
};

#define NUM_SYSCALLS        ((sizeof(syscalls)) / (sizeof(syscalls[0])))

void
syscall(void)
{
    struct trapframe *tf = current->tf;
    uint64_t arg[5];
    uint64_t num = tf->gpr.a0;

    if (num < NUM_SYSCALLS && syscalls[num] != NULL)
    {
        arg[0] = tf->gpr.a1;
        arg[1] = tf->gpr.a2;
        arg[2] = tf->gpr.a3;
        arg[3] = tf->gpr.a4;
        arg[4] = tf->gpr.a5;
        tf->gpr.a0 = (uintptr_t)syscalls[num](arg);
        return;
    }

    /* Undefined or out-of-range syscall numbers must not be treated as a
     * valid request.  test_lab5_syscall() checks this exact return value. */
    tf->gpr.a0 = (uintptr_t)(-E_INVAL);
}
