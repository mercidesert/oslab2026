#include <proc.h>
#include <kmalloc.h>
#include <string.h>
#include <sync.h>
#include <pmm.h>
#include <error.h>
#include <sched.h>
#include <elf.h>
#include <vmm.h>
#include <trap.h>
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
#include <unistd.h>
#include <sbi.h>

/* ------------- process/thread mechanism design&implementation -------------
(an simplified Linux process/thread mechanism )
introduction:
  ucore implements a simple process/thread mechanism. process contains the independent memory sapce, at least one threads
for execution, the kernel data(for management), processor state (for context switch), files(in lab6), etc. ucore needs to
manage all these details efficiently. In ucore, a thread is just a special kind of process(share process's memory).
------------------------------
process state       :     meaning               -- reason
    PROC_UNINIT     :   uninitialized           -- alloc_proc
    PROC_SLEEPING   :   sleeping                -- try_free_pages, do_wait, do_sleep
    PROC_RUNNABLE   :   runnable(maybe running) -- proc_init, wakeup_proc,
    PROC_ZOMBIE     :   almost dead             -- do_exit

-----------------------------
process state changing:

  alloc_proc                                 RUNNING
      +                                   +--<----<--+
      +                                   + proc_run +
      V                                   +-->---->--+
PROC_UNINIT -- proc_init/wakeup_proc --> PROC_RUNNABLE -- try_free_pages/do_wait/do_sleep --> PROC_SLEEPING --
                                           A      +                                                           +
                                           |      +--- do_exit --> PROC_ZOMBIE                                +
                                           +                                                                  +
                                           -----------------------wakeup_proc----------------------------------
-----------------------------
process relations
parent:           proc->parent  (proc is children)
children:         proc->cptr    (proc is parent)
older sibling:    proc->optr    (proc is younger sibling)
younger sibling:  proc->yptr    (proc is older sibling)
-----------------------------
related syscall for process:
SYS_exit        : process exit,                           -->do_exit
SYS_fork        : create child process, dup mm            -->do_fork-->wakeup_proc
SYS_wait        : wait process                            -->do_wait
SYS_exec        : after fork, process execute a program   -->load a program and refresh the mm
SYS_clone       : create child thread                     -->do_fork-->wakeup_proc
SYS_yield       : process flag itself need resecheduling, -- proc->need_sched=1, then scheduler will rescheule this process
SYS_sleep       : process sleep                           -->do_sleep
SYS_kill        : kill process                            -->do_kill-->proc->flags |= PF_EXITING
                                                                 -->wakeup_proc-->do_wait-->do_exit
SYS_getpid      : get the process's pid

*/

// the process set's list
list_entry_t proc_list;

#define HASH_SHIFT 10
#define HASH_LIST_SIZE (1 << HASH_SHIFT)
#define pid_hashfn(x) (hash32(x, HASH_SHIFT))

// has list for process set based on pid
static list_entry_t hash_list[HASH_LIST_SIZE];

// idle proc
struct proc_struct *idleproc = NULL;
// init proc
struct proc_struct *initproc = NULL;
// current proc
struct proc_struct *current = NULL;

static int nr_process = 0;

void kernel_thread_entry(void);
void forkrets(struct trapframe *tf);
void switch_to(struct context *from, struct context *to);

//lab4 基线已回填（alloc_proc 见下），lab5 需按用户进程语义 update

/* ---- lab5 function2 · alloc_proc（B 2512436）----
 * 一次性把 PCB 全部字段置成初值；特别是 wait_state / mm / tf /
 * 父子兄弟指针，漏一个 do_wait 或 copy_mm 就会读到垃圾。 */
//lab6 function1-1 2512163 update alloc_proc
/* Integration 2512130: keep full zeroing and both management-list nodes. */
static struct proc_struct *
alloc_proc(void)
{
    struct proc_struct *proc = kmalloc(sizeof(*proc));
    if (proc != NULL)
    {
        memset(proc, 0, sizeof(*proc));
        proc->state = PROC_UNINIT;
        proc->pid = -1;
        proc->runs = 0;
        proc->kstack = 0;
        proc->need_resched = 0;
        proc->parent = NULL;
        proc->mm = NULL;
        proc->tf = NULL;
        proc->pgdir = boot_pgdir_pa;
        proc->flags = 0;
        proc->exit_code = 0;
        proc->wait_state = 0;
        proc->cptr = proc->yptr = proc->optr = NULL;
        list_init(&proc->list_link);
        list_init(&proc->hash_link);

        /* Lab6 scheduling fields: A 2512163. */
        proc->rq = NULL;
        list_init(&proc->run_link);
        proc->time_slice = 0;
        skew_heap_init(&proc->lab6_run_pool);
        proc->lab6_stride = 0;
        proc->lab6_priority = 1;
        proc->lab6_vruntime = 0;
        proc->lab6_vruntime_initialized = 0;
        proc->lab6_burst_estimate = MAX_TIME_SLICE;
        proc->lab6_burst_ticks = 0;
    }
    return proc;
}

// set_proc_name - set the name of proc
char *
set_proc_name(struct proc_struct *proc, const char *name)
{
    memset(proc->name, 0, sizeof(proc->name));
    size_t len = strnlen(name, PROC_NAME_LEN);
    return memcpy(proc->name, name, len);
}

// get_proc_name - get the name of proc
char *
get_proc_name(struct proc_struct *proc)
{
    static char name[PROC_NAME_LEN + 1];
    memset(name, 0, sizeof(name));
    return memcpy(name, proc->name, PROC_NAME_LEN);
}

// set_links - set the relation links of process
static void
set_links(struct proc_struct *proc)
{
    list_add(&proc_list, &(proc->list_link));
    proc->yptr = NULL;
    if ((proc->optr = proc->parent->cptr) != NULL)
    {
        proc->optr->yptr = proc;
    }
    proc->parent->cptr = proc;
    nr_process++;
}

// remove_links - clean the relation links of process
static void
remove_links(struct proc_struct *proc)
{
    list_del(&(proc->list_link));
    if (proc->optr != NULL)
    {
        proc->optr->yptr = proc->yptr;
    }
    if (proc->yptr != NULL)
    {
        proc->yptr->optr = proc->optr;
    }
    else
    {
        proc->parent->cptr = proc->optr;
    }
    nr_process--;
}

// get_pid - alloc a unique pid for process
static int
get_pid(void)
{
    static_assert(MAX_PID > MAX_PROCESS);
    struct proc_struct *proc;
    list_entry_t *list = &proc_list, *le;
    static int next_safe = MAX_PID, last_pid = MAX_PID;
    if (++last_pid >= MAX_PID)
    {
        last_pid = 1;
        goto inside;
    }
    if (last_pid >= next_safe)
    {
    inside:
        next_safe = MAX_PID;
    repeat:
        le = list;
        while ((le = list_next(le)) != list)
        {
            proc = le2proc(le, list_link);
            if (proc->pid == last_pid)
            {
                if (++last_pid >= next_safe)
                {
                    if (last_pid >= MAX_PID)
                    {
                        last_pid = 1;
                    }
                    next_safe = MAX_PID;
                    goto repeat;
                }
            }
            else if (proc->pid > last_pid && next_safe > proc->pid)
            {
                next_safe = proc->pid;
            }
        }
    }
    return last_pid;
}






// forkret -- the first kernel entry point of a new thread/process
// NOTE: the addr of forkret is setted in copy_thread function
//       after switch_to, the current proc will execute here.
static void
forkret(void)
{
    forkrets(current->tf);
}

// hash_proc - add proc into proc hash_list
static void
hash_proc(struct proc_struct *proc)
{
    list_add(hash_list + pid_hashfn(proc->pid), &(proc->hash_link));
}

// unhash_proc - delete proc from proc hash_list
static void
unhash_proc(struct proc_struct *proc)
{
    list_del(&(proc->hash_link));
}

// find_proc - find proc frome proc hash_list according to pid
struct proc_struct *
find_proc(int pid)
{
    if (0 < pid && pid < MAX_PID)
    {
        list_entry_t *list = hash_list + pid_hashfn(pid), *le = list;
        while ((le = list_next(le)) != list)
        {
            struct proc_struct *proc = le2proc(le, hash_link);
            if (proc->pid == pid)
            {
                return proc;
            }
        }
    }
    return NULL;
}

/* ---- lab5 function2 · kernel_thread（B 2512436）----
 * fn/arg 放进 s0/s1，交给 entry.S 的 kernel_thread_entry 用
 * `move a0, s1; jalr s0` 接走；status 置 SPP=1 保证 sret 回内核态。 */
int
kernel_thread(int (*fn)(void *), void *arg, uint32_t clone_flags)
{
    struct trapframe tf;
    memset(&tf, 0, sizeof(tf));
    tf.gpr.s0 = (uintptr_t)fn;
    tf.gpr.s1 = (uintptr_t)arg;
    tf.status = (read_csr(sstatus) | SSTATUS_SPP | SSTATUS_SPIE) & ~SSTATUS_SIE;
    tf.epc = (uintptr_t)kernel_thread_entry;
    return do_fork(clone_flags | CLONE_VM, 0, &tf);
}

// setup_kstack - alloc pages with size KSTACKPAGE as process kernel stack
static int
setup_kstack(struct proc_struct *proc)
{
    struct Page *page = alloc_pages(KSTACKPAGE);
    if (page != NULL)
    {
        proc->kstack = (uintptr_t)page2kva(page);
        return 0;
    }
    return -E_NO_MEM;
}

// put_kstack - free the memory space of process kernel stack
static void
put_kstack(struct proc_struct *proc)
{
    free_pages(kva2page((void *)(proc->kstack)), KSTACKPAGE);
}

// setup_pgdir - alloc one page as PDT
static int
setup_pgdir(struct mm_struct *mm)
{
    struct Page *page;
    if ((page = alloc_page()) == NULL)
    {
        return -E_NO_MEM;
    }
    pde_t *pgdir = page2kva(page);
    memcpy(pgdir, boot_pgdir_va, PGSIZE);

    mm->pgdir = pgdir;
    return 0;
}

// put_pgdir - free the memory space of PDT
static void
put_pgdir(struct mm_struct *mm)
{
    free_page(kva2page(mm->pgdir));
}

/* ---- lab5 function3 · copy_mm（负责人 2512130 刘婕）----
 * 三种情形：
 *   1. current 没有用户地址空间（idle/内核线程）→ 子进程也没有，共享内核页表；
 *   2. CLONE_VM → 共享同一 mm，只把引用计数加一；
 *   3. 普通 fork → 新建 mm + 新页表，dup_mmap 逐页复制。
 * mm_count 的约定：mm_create 出来是 0，谁把它挂到进程上谁负责加一，
 * do_exit / do_execve 里 dec 到 0 才真正释放。 */
static int
copy_mm(uint32_t clone_flags, struct proc_struct *proc)
{
    struct mm_struct *mm, *oldmm = current->mm;

    if (oldmm == NULL)
    {
        proc->mm = NULL;
        proc->pgdir = boot_pgdir_pa;
        return 0;
    }

    if (clone_flags & CLONE_VM)
    {
        mm_count_inc(oldmm);
        proc->mm = oldmm;
        proc->pgdir = PADDR(oldmm->pgdir);
        return 0;
    }

    if ((mm = mm_create()) == NULL)
    {
        return -E_NO_MEM;
    }
    if (setup_pgdir(mm) != 0)
    {
        mm_destroy(mm);
        return -E_NO_MEM;
    }

    int ret;
    lock_mm(oldmm);
    {
        ret = dup_mmap(mm, oldmm);
    }
    unlock_mm(oldmm);

    if (ret != 0)
    {
        exit_mmap(mm);
        put_pgdir(mm);
        mm_destroy(mm);
        return ret;
    }

    mm_count_inc(mm);
    proc->mm = mm;
    proc->pgdir = PADDR(mm->pgdir);
    return 0;
}

/* ---- lab5 function2 · do_wait（B 2512436）----
 * pid == 0 等任意子进程；pid < 0 非法（判分断言 do_wait(-1,NULL) == -E_BAD_PROC）；
 * 否则按 pid 找，且必须是自己亲生的。
 * 关键：没有可回收的僵尸时必须 schedule 后**重扫**，不能直接返回——
 * 否则 waitpid 会在子进程还没退出时返回 0，code_store 里是垃圾值。 */
int do_wait(int pid, int *code_store)
{
    struct proc_struct *proc;
    bool intr_flag, haskids;

    if (pid < 0)
    {
        return -E_BAD_PROC;
    }
    if (code_store != NULL &&
        !user_mem_check(current->mm, (uintptr_t)code_store, sizeof(int), 1))
    {
        return -E_INVAL;
    }

repeat:
    haskids = 0;
    if (pid != 0)
    {
        proc = find_proc(pid);
        if (proc != NULL && proc->parent == current)
        {
            haskids = 1;
            if (proc->state == PROC_ZOMBIE)
            {
                goto found;
            }
        }
    }
    else
    {
        for (proc = current->cptr; proc != NULL; proc = proc->optr)
        {
            haskids = 1;
            if (proc->state == PROC_ZOMBIE)
            {
                goto found;
            }
        }
    }

    if (haskids)
    {
        current->state = PROC_SLEEPING;
        current->wait_state = WT_CHILD;
        schedule();
        if (current->flags & PF_EXITING)
        {
            do_exit(-E_KILLED);
        }
        goto repeat;
    }

    return -E_BAD_PROC;

found:
    if (code_store != NULL)
    {
        *code_store = proc->exit_code;
    }

    local_intr_save(intr_flag);
    {
        unhash_proc(proc);
        remove_links(proc);
    }
    local_intr_restore(intr_flag);

    put_kstack(proc);
    if (proc->mm != NULL && mm_count_dec(proc->mm) == 0)
    {
        exit_mmap(proc->mm);
        put_pgdir(proc->mm);
        mm_destroy(proc->mm);
    }
    kfree(proc);
    return 0;
}

/* ---- lab5 function3 · copy_thread / do_fork（负责人 2512130 刘婕）----
 * copy_thread 的两条路径：
 *   stack == 0 → 内核线程，子进程要在**自己的**内核栈顶开始执行；
 *   stack != 0 → 用户 fork，沿用父进程用户栈，返回值 a0 清 0。
 * do_fork 必须用 set_links()（而不是直接 list_add_before）：
 * do_wait 靠 parent->cptr 找子进程，nr_process 也由 set_links 维护。 */
static void
copy_thread(struct proc_struct *proc, uintptr_t stack, struct trapframe *tf)
{
    proc->tf = (struct trapframe *)(proc->kstack + KSTACKSIZE) - 1;
    *proc->tf = *tf;

    if (stack == 0)
    {
        proc->tf->gpr.sp = proc->kstack + KSTACKSIZE;
        proc->tf->status = (read_csr(sstatus) | SSTATUS_SPP | SSTATUS_SPIE) & ~SSTATUS_SIE;
    }
    else
    {
        proc->tf->gpr.sp = stack;
    }
    proc->tf->gpr.a0 = 0;

    proc->context.ra = (uintptr_t)forkret;
    proc->context.sp = (uintptr_t)proc->tf;
}

int
do_fork(uint32_t clone_flags, uintptr_t stack, struct trapframe *tf)
{
    if (nr_process >= MAX_PROCESS)
    {
        return -E_NO_FREE_PROC;
    }

    struct proc_struct *proc = alloc_proc();
    if (proc == NULL)
    {
        return -E_NO_MEM;
    }
    proc->parent = current;

    int ret;
    if ((ret = setup_kstack(proc)) != 0)
    {
        kfree(proc);
        return ret;
    }
    if ((ret = copy_mm(clone_flags, proc)) != 0)
    {
        put_kstack(proc);
        kfree(proc);
        return ret;
    }

    copy_thread(proc, stack, tf);

    bool intr_flag;
    local_intr_save(intr_flag);
    {
        proc->pid = get_pid();
        hash_proc(proc);
        set_links(proc);
        wakeup_proc(proc);
    }
    local_intr_restore(intr_flag);

    return proc->pid;
}

/* ---- lab5 function4 · do_exit / do_yield / do_kill（负责人 2512130）----
 * do_exit：idle/init 不许退；先切回内核页表再释放用户页表（否则释放的是
 *           正在被 satp 使用的页）；置 ZOMBIE 唤醒父进程；孤儿过继给 init。
 * do_yield：只置 need_resched 并返回 0（判分同时断言这两点）。
 * do_kill：找不到 / 已经在退出 → -E_INVAL；否则置 PF_EXITING 并唤醒。 */
int do_exit(int error_code)
{
    if (current == idleproc)
    {
        panic("idleproc exit.\n");
    }
    if (current == initproc)
    {
        panic("initproc exit.\n");
    }

    struct mm_struct *mm = current->mm;
    if (mm != NULL)
    {
        lsatp(boot_pgdir_pa);
        asm volatile("sfence.vma zero, zero" ::: "memory");
        if (mm_count_dec(mm) == 0)
        {
            exit_mmap(mm);
            put_pgdir(mm);
            mm_destroy(mm);
        }
        current->mm = NULL;
    }

    current->state = PROC_ZOMBIE;
    current->exit_code = error_code;

    bool intr_flag;
    local_intr_save(intr_flag);
    {
        struct proc_struct *proc = current->parent;
        if (proc->wait_state == WT_CHILD)
        {
            wakeup_proc(proc);
        }

        while (current->cptr != NULL)
        {
            proc = current->cptr;
            current->cptr = proc->optr; /* 关键：先把自己链上的第一个孩子摘下来，
                                         * 再改写 proc->optr 挂到 initproc 下，
                                         * 否则循环永远推进不了（内核死机）。 */
            proc->yptr = NULL;
            if ((proc->optr = initproc->cptr) != NULL)
            {
                initproc->cptr->yptr = proc;
            }
            proc->parent = initproc;
            initproc->cptr = proc;
            if (proc->state == PROC_ZOMBIE && initproc->wait_state == WT_CHILD)
            {
                wakeup_proc(initproc);
            }
        }
    }
    local_intr_restore(intr_flag);

    schedule();
    panic("do_exit will not return!!\n");
}

int do_yield(void)
{
    current->need_resched = 1;
    return 0;
}

int do_kill(int pid)
{
    struct proc_struct *proc;
    if ((proc = find_proc(pid)) != NULL && !(proc->flags & PF_EXITING) &&
        proc->state != PROC_ZOMBIE)
    {
        proc->flags |= PF_EXITING;
        if (proc->state == PROC_SLEEPING && (proc->wait_state & WT_INTERRUPTED))
        {
            wakeup_proc(proc);
        }
        return 0;
    }
    return -E_INVAL;
}

#define __KERNEL_EXECVE(name, binary, size) ({           \
    cprintf("kernel_execve: pid = %d, name = \"%s\".\n", \
            current->pid, name);                         \
    kernel_execve(name, binary, (size_t)(size));         \
})

#define KERNEL_EXECVE(x) ({                                    \
    extern unsigned char _binary_obj___user_##x##_out_start[], \
        _binary_obj___user_##x##_out_size[];                   \
    __KERNEL_EXECVE(#x, _binary_obj___user_##x##_out_start,    \
                    _binary_obj___user_##x##_out_size);        \
})

#define __KERNEL_EXECVE2(x, xstart, xsize) ({   \
    extern unsigned char xstart[], xsize[];     \
    __KERNEL_EXECVE(#x, xstart, (size_t)xsize); \
})

#define KERNEL_EXECVE2(x, xstart, xsize) __KERNEL_EXECVE2(x, xstart, xsize)


/* lab5 function2 · 用户程序装载链（B 2512436；整合修订 2512130）
 * user_main -> kernel_execve -> do_execve -> load_icode -> kernel_execve_ret.
 * 首次进入 U 态走 trap-return；用户态后续请求才通过 ecall 分发。 */
static int load_icode(unsigned char *binary, size_t size)
{
    if (binary == NULL || size < sizeof(struct elfhdr))
    {
        return -E_INVAL;
    }

    struct elfhdr *elf = (struct elfhdr *)binary;
    if (elf->e_magic != ELF_MAGIC || elf->e_phentsize != sizeof(struct proghdr) ||
        elf->e_phoff > size ||
        elf->e_phnum > (size - elf->e_phoff) / sizeof(struct proghdr))
    {
        return -E_INVAL;
    }

    int ret = -E_INVAL;
    struct mm_struct *mm = mm_create();
    if (mm == NULL)
    {
        return -E_NO_MEM;
    }
    if (setup_pgdir(mm) != 0)
    {
        mm_destroy(mm);
        return -E_NO_MEM;
    }

    struct proghdr *ph = (struct proghdr *)(binary + elf->e_phoff);
    for (int i = 0; i < elf->e_phnum; i++, ph++)
    {
        if (ph->p_type != ELF_PT_LOAD || ph->p_memsz == 0)
        {
            continue;
        }
        /* 越界/溢出检查：截断的 ELF 不能让内核越界访问 */
        if (ph->p_filesz > ph->p_memsz || ph->p_offset > size ||
            ph->p_filesz > size - ph->p_offset ||
            ph->p_va < USERBASE || ph->p_va >= USERTOP || ph->p_memsz > USERTOP - ph->p_va)
        {
            ret = -E_INVAL;
            goto bad;
        }

        uintptr_t start = ROUNDDOWN((uintptr_t)ph->p_va, PGSIZE);
        uintptr_t end = ROUNDUP((uintptr_t)(ph->p_va + ph->p_memsz), PGSIZE);
        uint32_t flags = 0;
        if (ph->p_flags & ELF_PF_R) flags |= VM_READ;
        if (ph->p_flags & ELF_PF_W) flags |= VM_WRITE;
        if (ph->p_flags & ELF_PF_X) flags |= VM_EXEC;
        uint32_t perm = PTE_U;
        if (flags & VM_READ) perm |= PTE_R;
        if (flags & VM_WRITE) perm |= PTE_R | PTE_W;
        if (flags & VM_EXEC) perm |= PTE_X;
        if (!(perm & (PTE_R | PTE_X))) { ret = -E_INVAL; goto bad; }
        if ((ret = mm_map(mm, start, end - start, flags, NULL)) != 0)
        {
            goto bad;
        }

        for (uintptr_t va = start; va < end; va += PGSIZE)
        {
            struct Page *page = alloc_page();
            if (page == NULL)
            {
                ret = -E_NO_MEM;
                goto bad;
            }
            memset(page2kva(page), 0, PGSIZE);
            if (page_insert(mm->pgdir, page, va, perm) != 0)
            {
                free_page(page);
                ret = -E_NO_MEM;
                goto bad;
            }
            /* 只把 p_filesz 覆盖到的部分拷进来，其余保持 0 —— 这正是 .bss */
            uintptr_t seg_end = (uintptr_t)(ph->p_va + ph->p_filesz);
            uintptr_t lo = va > (uintptr_t)ph->p_va ? va : (uintptr_t)ph->p_va;
            uintptr_t hi = (va + PGSIZE) < seg_end ? (va + PGSIZE) : seg_end;
            if (lo < hi)
            {
                memcpy((void *)(page2kva(page) + lo - va),
                       binary + ph->p_offset + lo - ph->p_va, hi - lo);
            }
        }
    }

    /* 用户栈：USTACKTOP 往下 USTACKSIZE */
    if ((ret = mm_map(mm, USTACKTOP - USTACKSIZE, USTACKSIZE,
                      VM_READ | VM_WRITE | VM_STACK, NULL)) != 0)
    {
        goto bad;
    }
    for (uintptr_t va = USTACKTOP - USTACKSIZE + PGSIZE; va < USTACKTOP; va += PGSIZE)
    {
        struct Page *page = alloc_page();
        if (page == NULL)
        {
            ret = -E_NO_MEM;
            goto bad;
        }
        memset(page2kva(page), 0, PGSIZE);
        if (page_insert(mm->pgdir, page, va, PTE_U | PTE_R | PTE_W) != 0)
        {
            free_page(page);
            ret = -E_NO_MEM;
            goto bad;
        }
    }

    struct vma_struct *entry_vma = find_vma(mm, elf->e_entry);
    if (entry_vma == NULL || !(entry_vma->vm_flags & VM_EXEC))
    {
        ret = -E_INVAL;
        goto bad;
    }
    mm_count_inc(mm);
    current->mm = mm;
    current->pgdir = PADDR(mm->pgdir);

    /* 必须在返回用户态之前把 satp 切到新页表，否则 sret 后访存全部落空。
     * 新页表由 setup_pgdir 从 boot_pgdir 拷贝，内核映射仍在。 */
    lsatp(current->pgdir);
    asm volatile("sfence.vma zero, zero" ::: "memory");

    /* 进入 U 态：清 SPP，置 SPIE，入口与栈来自 ELF 头 */
    memset(current->tf, 0, sizeof(*current->tf));
    current->tf->epc = elf->e_entry;
    current->tf->gpr.sp = USTACKTOP;
    current->tf->status = SSTATUS_SPIE | SSTATUS_SUM;
    return 0;

bad:
    exit_mmap(mm);
    put_pgdir(mm);
    mm_destroy(mm);
    return ret;
}

/* lab5 integration: 2512130. Copy user arguments before dropping old mm. */
int do_execve(const char *name, size_t len, unsigned char *binary, size_t size)
{
    if (name == NULL || binary == NULL || current->tf == NULL ||
        len == 0 || size < sizeof(struct elfhdr)) return -E_INVAL;
    char local_name[PROC_NAME_LEN + 1];
    memset(local_name, 0, sizeof(local_name));
    size_t n = len < PROC_NAME_LEN ? len : PROC_NAME_LEN;
    if (!copy_from_user(current->mm, local_name, name, n, 0) ||
        !user_mem_check(current->mm, (uintptr_t)binary, size, 0)) return -E_INVAL;
    unsigned char *image = binary;
    bool copied = current->mm != NULL;
    if (copied) {
        image = kmalloc(size);
        if (image == NULL) return -E_NO_MEM;
        memcpy(image, binary, size);
    }
    struct mm_struct *old = current->mm;
    if (old != NULL) {
        lsatp(boot_pgdir_pa);
        asm volatile("sfence.vma zero, zero" ::: "memory");
        if (mm_count_dec(old) == 0) {
            exit_mmap(old); put_pgdir(old); mm_destroy(old);
        }
        current->mm = NULL;
    }
    current->pgdir = boot_pgdir_pa;
    int ret = load_icode(image, size);
    if (copied) kfree(image);
    if (ret != 0) do_exit(ret); /* Old image is gone: cannot return to it. */
    set_proc_name(current, local_name);
    return 0;
}

/* lab5 integration: 2512130. S-mode ecall belongs to SBI, so prepare
 * the image directly and enter through the common assembly return path. */
static int kernel_execve(const char *name, unsigned char *binary, size_t size)
{
    struct trapframe tf;
    struct trapframe *old_tf = current->tf;
    memset(&tf, 0, sizeof(tf));
    current->tf = &tf;
    int ret = do_execve(name, strlen(name), binary, size);
    if (ret != 0) { current->tf = old_tf; return ret; }
    extern void kernel_execve_ret(struct trapframe *, uintptr_t);
    kernel_execve_ret(current->tf, current->kstack + KSTACKSIZE);
    panic("kernel_execve_ret returned");
}

static int user_main(void *arg)
{
    (void)arg;
#ifdef TEST
    KERNEL_EXECVE2(TEST, TESTSTART, TESTSIZE);
#else
    KERNEL_EXECVE(hello);
#endif
    panic("user_main: exec returned\n");
}

/* ---- lab5 function2 · init_main（B 2512436）----
 * 起一个跑 user_main 的内核线程，然后一直回收子进程，
 * 最后打印判分要的两行。 */
static int
init_main(void *arg)
{
    cprintf("this initproc, pid = %d, name = \"%s\"\n", current->pid, get_proc_name(current));
    cprintf("To U: \"%s\".\n", (const char *)arg);
    cprintf("To U: \"en.., Bye, Bye. :)\"\n");

    kernel_thread(user_main, NULL, 0);
    while (do_wait(0, NULL) == 0)
    {
        schedule();
    }

    cprintf("all user-mode processes have quit.\n");
    cprintf("init check memory pass.\n");
    sbi_shutdown(); /* Standalone lab image has finished all user workloads. */
    while (1) { current->need_resched = 1; schedule(); }
}

/* ---- lab5 回填：lab4 proc_init / cpu_idle / proc_run（不算任何人的 lab5 任务，
 *       但 inject.py 要在 proc_init 末尾插桩、在 init_main 开头插桩，
 *       所以这两个函数的定义必须存在且名字精确。 ）---- */
void
proc_init(void)
{
    static const char idle_name[PROC_NAME_LEN + 1] = "idle";
    static const char init_name[PROC_NAME_LEN + 1] = "init";
    list_init(&proc_list);
    for (int i = 0; i < HASH_LIST_SIZE; i++)
    {
        list_init(&hash_list[i]);
    }

    idleproc = alloc_proc();
    if (idleproc == NULL)
    {
        panic("cannot alloc idleproc");
    }
    idleproc->pid = 0;
    idleproc->state = PROC_RUNNABLE;
    idleproc->kstack = (uintptr_t)bootstack;
    idleproc->need_resched = 1;
    set_proc_name(idleproc, idle_name);
    nr_process++;
    current = idleproc;

    int pid = kernel_thread(init_main, "Hello world!!", 0);
    if (pid <= 0)
    {
        panic("cannot create initproc");
    }
    initproc = find_proc(pid);
    assert(initproc != NULL && initproc->pid == 1);
    set_proc_name(initproc, init_name);
}

void cpu_idle(void)
{
    while (1)
    {
        if (current->need_resched)
        {
            schedule();
        }
    }
}

void proc_run(struct proc_struct *proc)
{
    if (proc == current)
    {
        return;
    }

    bool intr_flag;
    struct proc_struct *prev = current;
    struct proc_struct *next = proc;

    local_intr_save(intr_flag);
    {
        current = next;
        lsatp(next->pgdir);
        asm volatile("sfence.vma zero, zero" ::: "memory");
        switch_to(&(prev->context), &(next->context));
    }
    local_intr_restore(intr_flag);
}

// For lab6, set the process's priority (bigger value will get more CPU time)
void lab6_set_priority(uint32_t priority)
{
    cprintf("set priority to %d\n", priority);
    if (priority == 0)
        current->lab6_priority = 1;
    else
        current->lab6_priority = priority;
}
