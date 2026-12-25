# 实验报告

## 实验基本信息

| 项目 | 内容 |
|---|---|
| 实验名称 | Lab 6：进程调度 |
| 小组成员 | 2512163-李思翰、2512130-刘婕、2512436-郭睿彤 |
| 完成日期 | 2026-12-24 |

### 小组分工

| 成员 | 负责的练习/模块 |
|---|---|
| 2512163-李思翰 | 功能模块一：调度框架准备、PCB 调度字段初始化、时钟中断更新和框架理解 |
| 2512130-刘婕 | 功能模块二：Round Robin 调度算法 |
| 2512436-郭睿彤 | 功能模块三：Stride Scheduling 调度算法 |

实验报告由三位成员分别提供本人模块的实现说明、最终提示词和测试记录，再由刘婕整理章节、检查术语并整理验证截图。

---

## 一、实验目的

本实验在前序实验的进程和中断机制上学习操作系统调度器，并完成两种调度策略。

1. 理解调度框架如何通过 `sched_class` 把通用调度流程与具体策略分开。
2. 完成 PCB 调度字段初始化、时钟节拍接入和通用 `schedule()` 流程。
3. 实现 RR 与 Stride，观察时间片轮转及进程优先级对 CPU 份额的影响。

---

## 二、实验环境

### 实验运行环境

| 项目 | 环境 |
|---|---|
| 目标系统 | RISC-V 64 位 ucore |
| 运行环境 | Ubuntu 虚拟机、QEMU `virt` 机器 |
| 编译和构建 | `riscv64-unknown-elf-gcc`、GNU Make |
| 调试/运行 | `qemu-system-riscv64` |
| 主机侧代码检查 | Windows、MinGW GCC |

### AI 编程工具

| 成员 | AI 编程工具 | 底层模型 | 备注 |
|---|---|---|---|
| 2512163-李思翰 | Codex | GPT-6.3-astra | 用于模块一代码与分析 |
| 2512130-刘婕 | Codex | GPT-6.3-astra | 用于 RR 实现、测试分析和报告整理 |
| 2512436-郭睿彤 | Codex | GPT-6.3-astra | 用于 Stride 实现与分析 |

---

## 三、实验整体逻辑分析

### 3.1 本章节的逻辑主线

Lab 6 的主线是把“选择下一个进程”的过程从固定策略改成可替换的调度框架。Lab 5 通过遍历全局进程链查找可运行进程；Lab 6 维护独立的运行队列，并由当前调度类实现队列操作和候选选择。RR 用双向链表按先后次序轮转；Stride 用斜堆按累计 stride 选择进程。

一次调度的过程是：时钟中断更新节拍并通知当前调度类；时间片耗尽时设置 `need_resched`；框架在临界区内把仍可运行的当前进程重新入队，取出候选进程并从队列移除；队列为空时运行 `idleproc`，否则在需要时切换上下文。具体队列结构和选择规则由 RR 或 Stride 提供。

### 3.2 功能的逐步实现

1. 在 `alloc_proc()` 中为新 PCB 初始化队列归属、链表节点、时间片和 Stride 字段，保证加入调度器前状态有效。
2. 在 `interrupt_handler()` 中保留已有中断分派，并把时钟节拍交给 `sched_class_proc_tick()`。
3. 在 `schedule()` 中实现临界区、当前进程重新入队、候选选择、统一出队、idle 回退和上下文切换。
4. 实现 RR：队尾入队、队首选择、时间片耗尽后请求重调度。
5. 实现 Stride：用斜堆选择累计 stride 较小的进程，按优先级更新其 stride。

### 3.3 调度框架理解

`struct sched_class` 用函数指针表达策略接口。框架在初始化、唤醒、选择进程和时钟节拍到来时调用这些接口，因此通用代码不需要知道当前使用 RR 还是 Stride。

| 成员 | 作用 | 调用时机 |
|---|---|---|
| `name` | 标识当前调度类 | `sched_init()` 初始化时 |
| `init` | 初始化对应队列 | 选择调度类后 |
| `enqueue` | 将可运行进程放入策略队列 | 唤醒进程或当前进程仍可运行时 |
| `dequeue` | 将选中的进程移出策略队列 | `pick_next()` 返回候选后 |
| `pick_next` | 返回下一候选进程 | `schedule()` 选择进程时 |
| `proc_tick` | 消耗时间片并提出重调度请求 | 时钟中断处理当前普通进程时 |

Lab 5 中没有独立 `run_queue`；`schedule()` 扫描全局 `proc_list`。Lab 6 的 `run_queue` 同时有 `run_list` 和 `lab6_run_pool`，因为 RR 与 Stride 使用不同的数据结构；活动调度类只操作自己对应的部分。`proc_num` 和 `max_time_slice` 是两种策略都需要的队列信息。

Lab 6 的相关初始化顺序为 `pmm_init()`、`vmm_init()`、`sched_init()`、`proc_init()`、`clock_init()`、`intr_enable()`。`sched_init()` 在 `proc_init()` 前运行，以便进程创建、唤醒时已有初始化好的调度类和运行队列；时钟设置完成后才打开中断。Lab 5 的 `wakeup_proc()` 主要改变进程状态并清除等待标记；Lab 6 还需把被唤醒的非当前进程加入活动调度类的队列，当前进程和 idle 不重复入队。

```mermaid
flowchart TD
    A[时钟中断] --> B[更新时钟并调用 proc_tick]
    B --> C{need_resched}
    C -- 否 --> D[继续当前进程]
    C -- 是 --> E[schedule 临界区]
    E --> F[当前进程仍可运行则入队]
    F --> G[pick_next 后统一 dequeue]
    G --> H{候选是否为空}
    H -- 是 --> I[idleproc]
    H -- 否 --> J[必要时 proc_run]
```

切换策略时，`sched_init()` 将 `sched_class` 设为 `default_sched_class`（RR）或 `stride_sched_class`（Stride），然后调用该类的 `init()`。`schedule()`、唤醒流程和时钟入口保持使用统一接口。

---

## 四、实验内容与实现

### 功能模块一：调度器框架准备、代码更新与理解

**负责人：** 2512163-李思翰

#### 模块功能描述

本模块为两种调度算法提供公共运行流程：初始化 PCB 调度字段，在时钟中断中转发节拍，并实现 `schedule()` 的队列与上下文切换顺序。

**需要实现/修改的函数：**

```c
static struct proc_struct *alloc_proc(void);
void interrupt_handler(struct trapframe *tf);
void schedule(void);
```

`alloc_proc()` 在保留既有 PCB 初始化的基础上设置 `rq=NULL`、初始化 `run_link` 和 `lab6_run_pool`、令 `time_slice=0`、`lab6_stride=0`、`lab6_priority=1`。`interrupt_handler()` 在时钟分支安排下一次时钟事件、增加 `ticks`，并在 `current` 有效时调用 `sched_class_proc_tick(current)`。`schedule()` 在中断保护下先清除 `need_resched`，仅将 `PROC_RUNNABLE` 当前进程重新入队，再选择和统一移除候选者；队列为空时使用 idle，只有候选不同于当前进程时才调用 `proc_run()`。

#### 最终提示词

**任务一：`alloc_proc()`**

[PROMPT]

请在 `kern/process/proc.c` 的 `//lab6 function1-1 YOUR CODE update alloc_proc` 处更新 `static struct proc_struct *alloc_proc(void)`，保留 Lab4/Lab5 的字段初始化并补齐 Lab6 调度字段。只输出该函数代码。

[RELY]

PCB 包含 `rq`、`run_link`、`time_slice`、`lab6_run_pool`、`lab6_stride`、`lab6_priority`；可使用已有内存、清零、链表和斜堆初始化接口。

[GUARANTEE]

不删除既有 PCB 初始化，不改头文件或其他函数，不提前入队，也不将新进程设为 `PROC_RUNNABLE`。

[SPECIFICATION]

分配失败返回 `NULL`。成功时令 `rq=NULL`、`run_link` 自环、`time_slice=0`、斜堆节点为空、`lab6_stride=0`、`lab6_priority=1`，其余既有字段保持正确初值。

**任务二：`interrupt_handler()`**

[PROMPT]

请在 `kern/trap/trap.c` 的 `//lab6 function1-2 YOUR CODE update interrupt_handler` 处更新 `void interrupt_handler(struct trapframe *tf)`，把时钟节拍交给 Lab6 调度框架。只输出该函数代码。

[RELY]

已有 `IRQ_S_TIMER`、`IRQ_S_SOFT`、`clock_set_next_event()`、`ticks`、`current` 和 `sched_class_proc_tick()`。框架和调度类负责时间片和重调度。

[GUARANTEE]

保留其他中断分支；不在此函数直接递减时间片、调用 `schedule()` 或 `proc_run()`；不修改公开接口。

[SPECIFICATION]

解码 `cause` 后，在时钟分支重设下一次时钟事件、递增 `ticks`，仅当 `current != NULL` 时调用 `sched_class_proc_tick(current)`。移除会触发 `DEBUG_GRADE` EOT panic、打断 priority 测试的周期 `print_ticks()` 调用。

**任务三：`schedule()`**

[PROMPT]

请在 `kern/schedule/sched.c` 实现通用 `void schedule(void)`，使用现有调度类封装函数和 `proc_run()`。本函数只实现框架流程，不实现 RR 或 Stride 算法。

[RELY]

已有 `current`、`idleproc`、`sched_class_enqueue()`、`sched_class_dequeue()`、`sched_class_pick_next()`。`pick_next()` 只返回候选者；框架负责统一出队。中断状态使用 `local_intr_save()` / `local_intr_restore()` 保存恢复。

[GUARANTEE]

不修改 `sched_init()`、`wakeup_proc()`、调度类接口和上下文切换函数；睡眠、僵尸及 idle 不进入普通运行队列。

[SPECIFICATION]

在临界区内清除当前 `need_resched`；当前进程仅在 `PROC_RUNNABLE` 时重新入队；调用一次 `pick_next()`，非空时调用一次 `dequeue()`，空时回退到 `idleproc`；递增 `next->runs`，仅在 `next != current` 时调用 `proc_run(next)`，最后恢复中断状态。

#### 实现迭代过程

本模块按 PCB、时钟中断、调度流程三个任务分别设计提示词，并结合实际结构体和课程测试逐项核对。时钟分支增加 `current != NULL` 检查，避免内核启动早期访问空指针；时间片逻辑只转发给当前调度类；保留软中断和未知中断分支。调度行为的主机侧检查覆盖 `RUNNABLE`、`SLEEPING`、`ZOMBIE`、idle、再次选择当前进程、中断状态恢复和唤醒流程，记录为 12 组场景全部通过。`sched.o`、`proc.o` 和带临时前向声明的 `trap.o` 通过交叉编译检查。

### 功能模块二：Round Robin 调度算法

**负责人：** 2512130-刘婕

#### 模块功能描述

RR 使用循环双向链表保存等待运行的进程。入队时插入队尾，选择时返回队首，时间片耗尽时设置 `need_resched`，由通用框架负责再次调度。

**需要实现/修改的函数：**

```c
static void RR_init(struct run_queue *rq);
static void RR_enqueue(struct run_queue *rq, struct proc_struct *proc);
static void RR_dequeue(struct run_queue *rq, struct proc_struct *proc);
static struct proc_struct *RR_pick_next(struct run_queue *rq);
static void RR_proc_tick(struct run_queue *rq, struct proc_struct *proc);
```

`RR_init()` 初始化链表、计数和最大时间片。`RR_enqueue()` 检查成员关系，修正无效时间片并从队尾入队。有效剩余时间片会保留。`RR_dequeue()` 验证队列归属，摘除并重置节点，清除 `proc->rq` 并递减计数。`RR_pick_next()` 只读取队首，不修改队列；空队列返回 `NULL`。`RR_proc_tick()` 递减正时间片，耗尽后设置 `need_resched`，不直接切换。

#### 与 Lab 5 的函数差异

Lab 5 的 `schedule()` 扫描 `proc_list`，按进程状态找下一个可运行进程；Lab 6 的 `schedule()` 通过 `sched_class` 先把当前仍可运行进程入队，再调用 `pick_next()` 和 `dequeue()`。这一变化让同一套框架能使用不同策略。若只沿用 Lab 5 的链表扫描，RR 队列和 Stride 斜堆中的顺序都不会被使用；若唤醒流程只改进程状态而未入队，调度器也无法从策略队列中选到该进程。

#### 最终提示词

[PROMPT]

请在 `kern/schedule/default_sched.c` 的 Lab6 代码位置实现 RR 调度类的五个函数，并定义名称为 `RR_scheduler` 的 `default_sched_class`。只实现 RR 算法，不修改调度框架或 Stride 文件。

[RELY]

使用课程的 `struct run_queue`、`struct proc_struct`、`MAX_TIME_SLICE` 以及 `list_init()`、`list_add_before()`、`list_del_init()`、`list_next()`、`list_empty()`、`le2proc()` 和 `assert()`。框架在临界区内更新队列，并在选中候选者后负责调用一次 `dequeue()`。

[GUARANTEE]

保持五个函数签名和课程 ABI。`pick_next()` 只读候选，不移除节点；算法不调用 `schedule()` 或 `proc_run()`。维护 `run_link`、`rq` 和 `proc_num` 一致，不要求测试 PCB 预先设置为 `PROC_RUNNABLE`。

[SPECIFICATION]

初始化空链表、零计数、最大时间片和空堆根。入队从队尾插入；时间片小于等于 0 或超过最大值时重置为最大值，否则保留剩余值；拒绝重复入队。出队验证归属，摘除并重置节点，清空 `rq` 并减计数；错误队列删除和重复删除应被拒绝。选择时空队列返回 `NULL`，非空返回队首。tick 只递减正时间片并在耗尽时设置 `need_resched`。验证空队列、FIFO、中间节点删除和重入、时间片边界和轮转。

#### 实现迭代过程

课程 RR 测试会直接初始化独立的 `run_queue`，所以 `RR_init()` 必须自行设置 `max_time_slice=MAX_TIME_SLICE`，不能依赖外层 `sched_init()` 预先赋值。宿主侧检查覆盖负数、0、1、5、6 等时间片边界；有效剩余时间片保留，非法值重置为最大值。实际 RR 接口检查通过，三个等权进程进行 3000 次选择时各被选择 1000 次；5000 次混合入队、出队操作与队列模型一致。重入和非法删除测试也按预期通过。

#### 拓展思考

要让 RR 支持优先级，提示词需先说明优先级如何影响调度。若采用多级队列，应明确每级内部按 RR 轮转、跨级选择规则、时间片配置、优先级变更时的队列迁移、唤醒进程的插入位置和防止低优先级进程饥饿的策略，并为这些行为指定测试。当前 RR 使用单一队列，不含每 CPU 队列、跨核唤醒或负载均衡；`local_intr_save()` 只能保护本 hart，不能单独保证多核并发安全。多核扩展还需定义锁、进程迁移、重调度通知及并发测试。

### 功能模块三：Stride Scheduling 调度算法

**负责人：** 2512436-郭睿彤

#### 模块功能描述

Stride 使用斜堆保存可运行进程，以累计 `lab6_stride` 较小的进程为下一候选。每次选中后，按 `BIG_STRIDE / lab6_priority` 增加其 stride；优先级越高，步长越小，长期获得的 CPU 份额越大。

**需要实现/修改的函数：**

```c
static int proc_stride_comp_f(void *a, void *b);
static void stride_init(struct run_queue *rq);
static void stride_enqueue(struct run_queue *rq, struct proc_struct *proc);
static void stride_dequeue(struct run_queue *rq, struct proc_struct *proc);
static struct proc_struct *stride_pick_next(struct run_queue *rq);
static void stride_proc_tick(struct run_queue *rq, struct proc_struct *proc);
```

`stride_init()` 初始化空堆和队列参数。`stride_enqueue()`、`stride_dequeue()` 更新堆根、节点状态、队列归属与计数。`stride_pick_next()` 取堆根并更新 stride，框架紧接着将该进程出队；更新键值后到出队前不能再操作堆。`stride_proc_tick()` 与 RR 一样处理时间片耗尽。

若所有进程的累计 stride 在足够长时间内接近，则进程 (i) 的运行次数 (n_i) 乘以步长 (BIG\_STRIDE / p_i) 大致相等：

\[
n_i\frac{BIG\_STRIDE}{p_i}\approx K
\quad\Longrightarrow\quad n_i\propto p_i.
\]

因此优先级比例为 `1:2:3:4:5` 的持续负载，其运行次数长期近似按此比例分配。有限运行时间、整数除法、同键选择顺序及启动和退出开销会造成偏差。优先级 0 按 1 处理；计算得到的步长至少为 1。比较器使用无符号差值判断 32 位回绕，前提是待比较的累计 stride 实际跨度小于 `2^31`；这项比较方法不保证任意长期跨度下仍可全序比较。

#### 最终提示词

[PROMPT]

请在 `kern/schedule/default_sched_stride.c` 的 `//lab6 function3 YOUR CODE` 处实现 Stride 比较器、初始化、入队、出队、选择和 tick 六个函数，并定义名称为 `stride_scheduler` 的 `stride_sched_class`。只修改该文件的 Lab6 实现。

[RELY]

使用课程的 `struct run_queue`、`struct proc_struct`、`skew_heap_init()`、`skew_heap_insert()`、`skew_heap_remove()`、`le2proc()` 和 `assert()`。比较函数的返回方向应按 `skew_heap.h` 的实际约定核对。

[GUARANTEE]

保持函数签名和公共结构不变。堆操作后写回根指针，并维护 PCB 节点、`rq` 和 `proc_num`。`pick_next()` 空队列返回 `NULL`；非空取根、更新 stride 后返回，随后由框架立即 dequeue。不在算法内部切换进程。

[SPECIFICATION]

每次选中进程后按 `BIG_STRIDE / priority` 增加 stride；优先级 0 按 1 处理，步长至少为 1。使用无符号算术处理 32 位回绕，比较器返回堆接口要求的 -1、0 或 1，并说明半区间比较的跨度前提。tick 递减正时间片，耗尽时设置 `need_resched`。测试空队列、队列归属和节点复用、时间片、优先级边界、回绕及不同优先级进程的运行比例。

#### 实现迭代过程

提交记录显示 Stride 文件以课程斜堆接口和 PCB 字段实现，使用 `-std=gnu11 -Wall -Wextra -Werror` 编译。宿主测试包括优先级 1 至 5 的五个进程运行 1500 次，实际计数为 `100, 200, 300, 400, 500`，并检查空队列、时间片耗尽和 32 位回绕。该结果是 B 提供的宿主侧测试，不是 QEMU 运行计数。

### Challenge

本组未实现 Challenge 1（FIFO、SJF 等其他调度算法）或 Challenge 2（CFS）。本报告覆盖课程三个必做功能模块。

---

## 五、测试与验证

### 课程评分

RR 和 Stride 的 `make grade` 结果均为 `Total Score: 60/60`。课程评分程序检查 RR Scheduler、Stride Scheduler 和 priority 输出。Stride 策略评分截图如下；报告按模板保留一张 `make grade` 结果图。

![Stride 策略 make grade 结果](./images/stride-grade.png)

本次截图中评分结果为 60/60。截图上方另有自动化脚本对独立 `make qemu` 的超时提示，该交互式目标并非自动退出测试；该提示不属于 `make grade` 评分结果。课程评分通过 `make grade` 内部启动 QEMU 完成。

### `make qemu` 运行说明

直接执行 `make qemu` 前，需要先选择一个用户测试程序并构建，例如：

```sh
make clean
make SCHED=stride build-hello
make SCHED=stride qemu
```

`build-hello` 会给 `proc.c` 提供 `TESTSTART`、`TESTSIZE` 等测试程序定义。若清理后直接执行 `make qemu`，内核链接会因这两个符号未定义而失败。`user/testbss.c` 中越界访问对应内存异常测试，编译器给出的数组边界 warning 是该测试源码触发的预期警告。

本次 QEMU 运行使用 Stride 调度器执行 `hello`，输出 `sched class: stride_scheduler`、`hello pass.` 和 `init check memory pass.`：

![Stride 调度器下的 QEMU hello 运行结果](./images/qemu-hello-stride.png)

### 已有模块测试记录

- 模块一：RISC-V 交叉编译记录中 `sched.o`、`proc.o` 通过；`trap.o` 在临时验证副本中补充前向声明后通过。真实 `sched.c` 的主机侧框架检查覆盖 12 组场景，记录结果全部通过。
- 模块二：课程 RR 接口测试通过；宿主侧边界、队列顺序、节点重用和轮转检查通过。宿主测试与目标 QEMU 测试分别记录，不互相替代。
- 模块三：B 提供的斜堆宿主测试通过，1500 次选择计数为 `100, 200, 300, 400, 500`。

---

## 六、实验总结与收获

### 对操作系统的理解

1. **调度机制与策略分离。** `sched_class` 把初始化、入队、出队、候选选择和时钟处理定义为统一接口；RR 与 Stride 分别实现策略，框架流程无需按算法分支。
2. **就绪队列和进程管理链表用途不同。** `proc_list` 用于管理系统全部进程；RR 的 `run_list` 和 Stride 的斜堆仅保存等待 CPU 的候选进程。运行队列数据结构不能代替全局进程关系。
3. **时间片、抢占请求和上下文切换是三个步骤。** 时钟中断传递 tick，调度类更新时间片并设置 `need_resched`，框架随后选择下一个进程并通过 `proc_run()` 切换。设置标志本身不会完成切换。
4. **RR 与 Stride 的分配依据不同。** RR 按队列顺序轮流运行；Stride 根据优先级调整虚拟运行步长，从而分配不同的长期 CPU 份额。
5. **运行队列更新需要保持不变量。** 入队和出队必须同步维护节点、`rq` 归属和 `proc_num`。断言可以发现重复操作和错误归属，但不能代替调度框架的临界区保护。

OS 原理中重要但本实验没有实现的内容包括多核负载均衡、每 CPU 运行队列与跨核唤醒、实时任务截止期调度、优先级继承和完整的 CFS。

### AI 协作开发的经验

提示词先列出实际函数签名、可用字段和接口边界，再写清楚前置条件、后置条件、状态不变量和边界测试，有助于让生成代码贴合课程框架。检查不能只停留在编译：需要用课程接口测试核对队列状态，并把主机检查、QEMU 运行和 `make grade` 的结论分开记录。出现 `TESTSTART`、`TESTSIZE` 链接错误时，应先检查是否通过 `build-<测试程序>` 生成了对应测试符号，而不是直接改动内核代码。
