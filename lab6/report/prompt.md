# Lab6 最终提示词

本文件按课程要求的四段式结构整理三个功能模块中实际使用的最终提示词。每段均包含 `[PROMPT]`、`[RELY]`、`[GUARANTEE]`、`[SPECIFICATION]`。

## 功能模块一：调度器框架准备与更新

负责人：李思翰（2512163）

### 任务一：更新 `alloc_proc()`

[PROMPT]

你是一名熟悉 RISC-V ucore 的操作系统内核开发者。请在 `kern/process/proc.c` 中，按照 `//lab6 function1-1 YOUR CODE update alloc_proc` 标记完成 Lab6 对 `static struct proc_struct *alloc_proc(void)` 的更新。保留 Lab4/Lab5 已有的进程控制块初始化，并补齐 Lab6 调度字段初始化。只输出需要替换或新增的 C 代码，不改动其他函数、头文件和公共接口。

[RELY]

`struct proc_struct` 包含 `rq`、`run_link`、`time_slice`、`lab6_run_pool`、`lab6_stride`、`lab6_priority`。可使用已有的 `kmalloc()`、`memset()`、`list_init()` 和 `skew_heap_init()`。原有初始化包括 `PROC_UNINIT`、PID、父子兄弟关系、内核栈、页目录、trapframe、名字、退出码和等待状态等字段。

[GUARANTEE]

保留函数签名和 `static` 属性；不修改 `proc.h`、其他函数或字段定义；不提前把新进程放进运行队列，也不把它设置为 `PROC_RUNNABLE`。所有既有 PCB 字段仍须处于原有正确初始状态。

[SPECIFICATION]

申请 PCB 失败时返回 `NULL`。申请成功后，初始化原有字段，并设置 `rq=NULL`、`run_link` 为自环、`time_slice=0`、`lab6_run_pool` 为空、`lab6_stride=0`、`lab6_priority=1`。代码应与当前头文件字段和函数声明一致。

### 任务二：更新 `interrupt_handler()`

[PROMPT]

你是一名熟悉 RISC-V ucore 中断与进程调度的内核开发者。请在 `kern/trap/trap.c` 中，按照 `//lab6 function1-2 YOUR CODE update interrupt_handler` 标记完成 `void interrupt_handler(struct trapframe *tf)` 的 Lab6 更新。基于已有中断处理逻辑，将时钟节拍交给当前调度类。只输出该函数的完整代码，不重写 `exception_handler()` 或其他中断入口。

[RELY]

已有 `IRQ_S_TIMER`、`IRQ_S_SOFT`、`clock_set_next_event()`、全局 `ticks`、全局 `current` 和 `sched_class_proc_tick()`。调度框架负责处理 idle 和各调度算法的时间片。trapframe 的 `cause` 最高位标记异步中断。

[GUARANTEE]

保留软件中断和未知中断分支；不在中断处理函数里直接递减时间片、设置普通进程的 `need_resched`、调用 `schedule()` 或 `proc_run()`；不改变公开接口。

[SPECIFICATION]

清除 `cause` 的中断标记位后分派中断。时钟中断分支依次安排下一次时钟事件、递增 `ticks`，并仅在 `current != NULL` 时调用 `sched_class_proc_tick(current)`。保留其他中断处理行为。删除会在 `DEBUG_GRADE` 下触发 EOT panic 的周期性 `print_ticks()` 调用，以免中断长时间运行的 priority 测试。

### 任务三：实现通用 `schedule()`

[PROMPT]

你是一名熟悉 RISC-V ucore 调度框架的内核开发者。请在 `kern/schedule/sched.c` 中实现 `void schedule(void)`，使用文件中已有的 `sched_class_enqueue()`、`sched_class_dequeue()`、`sched_class_pick_next()` 和 `proc_run()`。本函数只实现调度框架流程，不写 RR 或 Stride 的算法细节。只输出 `schedule()` 函数代码。

[RELY]

全局变量 `current`、`idleproc`、运行队列 `rq` 和当前 `sched_class` 已存在。`struct proc_struct` 包含 `state`、`need_resched` 和 `runs`。封装函数会排除 idle；调度类的 `pick_next()` 只返回候选者，不负责出队；队列临界区由 `local_intr_save()` / `local_intr_restore()` 保护。

[GUARANTEE]

不修改调度类接口、`sched_init()`、`wakeup_proc()` 或上下文切换函数。不能把睡眠进程、僵尸进程或 idle 放入普通运行队列。不同算法均由相同框架调用。

[SPECIFICATION]

在临界区内先清除当前进程的 `need_resched`。仅当当前进程为 `PROC_RUNNABLE` 时重新入队。调用一次 `pick_next()`；若返回非空候选，则由框架调用一次 `dequeue()`；若为空则选择 `idleproc`。递增被选进程的 `runs`，仅在 `next != current` 时调用 `proc_run(next)`，最后恢复原中断状态。覆盖当前进程仍可运行、睡眠、僵尸、队列为空和再次选中自身等情况。

## 功能模块二：Round Robin 调度算法

负责人：刘婕（2512130）

[PROMPT]

请在 `kern/schedule/default_sched.c` 的 Lab6 代码位置实现 RR 调度类：`RR_init`、`RR_enqueue`、`RR_dequeue`、`RR_pick_next`、`RR_proc_tick`，并定义全局 `default_sched_class`，其名称为 `RR_scheduler`。使用课程提供的结构体、链表接口和断言。只实现 RR 算法，不修改调度框架或 Stride 源文件。

[RELY]

`struct run_queue` 有 `run_list`、`proc_num` 和 `max_time_slice`；`struct proc_struct` 有 `rq`、`run_link`、`time_slice` 和 `need_resched`。课程定义 `MAX_TIME_SLICE=5`。可使用 `list_init()`、`list_add_before()`、`list_del_init()`、`list_next()`、`list_empty()`、`le2proc()` 和 `assert()`。框架在临界区内调用队列更新接口，并在选中后负责调用一次 `dequeue()`。

[GUARANTEE]

五个接口的签名和课程 ABI 不变。`pick_next()` 只读候选，不移除队列节点；算法不直接调用 `schedule()` 或 `proc_run()`。维护 `run_link`、`rq` 和 `proc_num` 的一致性，不依赖测试 PCB 的 `state` 已设置为 `PROC_RUNNABLE`。

[SPECIFICATION]

`RR_init()` 初始化空链表、零计数、最大时间片和空堆根。`RR_enqueue()` 把进程放到队尾；无效时间片（小于等于 0 或大于最大值）重置为最大值，有效剩余时间片保留；拒绝重复入队并更新归属和计数。`RR_dequeue()` 校验队列归属，摘除并重置节点，清空 `rq` 并减计数；错误队列删除及重复删除应被拒绝。`RR_pick_next()` 返回队首进程，空队列返回 `NULL`。`RR_proc_tick()` 对正时间片减一，耗尽时设置 `need_resched`，不自行切换。测试空队列、FIFO、中间节点删除和重入、剩余及无效时间片、重复成员操作、时间片耗尽和多个持续可运行进程的轮转。

## 功能模块三：Stride Scheduling 调度算法

负责人：郭睿彤（2512436）

[PROMPT]

请在 `kern/schedule/default_sched_stride.c` 的 `//lab6 function3 YOUR CODE` 位置实现 Stride 调度类的 `proc_stride_comp_f`、`stride_init`、`stride_enqueue`、`stride_dequeue`、`stride_pick_next`、`stride_proc_tick`，并定义全局 `stride_sched_class`，其名称为 `stride_scheduler`。根据 `lab6_stride` 和 `lab6_priority` 维护调度顺序。只填写该文件的 Lab6 实现，不修改公共头文件、RR 实现或通用调度框架。

[RELY]

`struct run_queue` 有 `lab6_run_pool`、`proc_num` 和 `max_time_slice`；`struct proc_struct` 有嵌入式 `lab6_run_pool`、`lab6_stride`、`lab6_priority`、`rq`、`time_slice` 和 `need_resched`。可使用 `skew_heap_init()`、`skew_heap_insert()`、`skew_heap_remove()`、`le2proc()` 和 `assert()`。课程的堆比较函数约定必须依据 `skew_heap.h` 核对返回值方向。

[GUARANTEE]

函数签名、类名和公共结构不变。斜堆操作后写回根指针；入队、出队时正确维护节点、`rq` 和 `proc_num`。`pick_next()` 空队列返回 `NULL`；非空时取当前最小 stride 进程并按优先级更新 stride，随后由框架立即出队。算法不直接切换进程。

[SPECIFICATION]

初始化空斜堆和队列计数，并设置最大时间片。入队校验进程尚未在队列中，修复无效时间片后插入斜堆；出队删除指定节点并重置节点状态。每次选中进程后按 `BIG_STRIDE / priority` 增加 stride；优先级 0 按 1 处理，步长最小为 1。使用无符号算术处理 32 位回绕，比较器返回堆接口要求的 -1、0 或 1；说明并遵守半区间比较成立的前提。时钟 tick 递减正时间片，耗尽时置 `need_resched`。验证空队列、节点维护、时间片、边界优先级、回绕及 `priority.c` 中不同优先级进程的运行比例。
