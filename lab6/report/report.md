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

本模块为各调度算法提供公共运行流程：初始化 PCB 调度字段，在时钟中断中转发节拍，并实现 `schedule()` 的队列与上下文切换顺序。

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

请在 `kern/schedule/default_sched.c` 的 Lab6 代码位置实现 RR 调度类：`RR_init`、`RR_enqueue`、`RR_dequeue`、`RR_pick_next`、`RR_proc_tick`，并定义全局 `default_sched_class`，其名称为 `RR_scheduler`。使用课程提供的结构体、链表接口和断言。只实现 RR 算法，不修改调度框架或 Stride 源文件。

[RELY]

`struct run_queue` 有 `run_list`、`proc_num` 和 `max_time_slice`；`struct proc_struct` 有 `rq`、`run_link`、`time_slice` 和 `need_resched`。课程定义 `MAX_TIME_SLICE=5`。可使用 `list_init()`、`list_add_before()`、`list_del_init()`、`list_next()`、`list_empty()`、`le2proc()` 和 `assert()`。框架在临界区内调用队列更新接口，并在选中后负责调用一次 `dequeue()`。

[GUARANTEE]

五个接口的签名和课程 ABI 不变。`pick_next()` 只读候选，不移除队列节点；算法不直接调用 `schedule()` 或 `proc_run()`。维护 `run_link`、`rq` 和 `proc_num` 的一致性，不依赖测试 PCB 的 `state` 已设置为 `PROC_RUNNABLE`。

[SPECIFICATION]

`RR_init()` 初始化空链表、零计数、最大时间片和空堆根。`RR_enqueue()` 把进程放到队尾；无效时间片（小于等于 0 或大于最大值）重置为最大值，有效剩余时间片保留；拒绝重复入队并更新归属和计数。`RR_dequeue()` 校验队列归属，摘除并重置节点，清空 `rq` 并减计数；错误队列删除及重复删除应被拒绝。`RR_pick_next()` 返回队首进程，空队列返回 `NULL`。`RR_proc_tick()` 对正时间片减一，耗尽时设置 `need_resched`，不自行切换。测试空队列、FIFO、中间节点删除和重入、剩余及无效时间片、重复成员操作、时间片耗尽和多个持续可运行进程的轮转。


#### 实现迭代过程

课程 RR 测试会直接初始化独立的 `run_queue`，所以 `RR_init()` 必须自行设置 `max_time_slice=MAX_TIME_SLICE`，不能依赖外层 `sched_init()` 预先赋值。宿主侧检查覆盖负数、0、1、5、6 等时间片边界；有效剩余时间片保留，非法值重置为最大值。实际 RR 接口检查通过，三个等权进程进行 3000 次选择时各被选择 1000 次；5000 次混合入队、出队操作与队列模型一致。重入和非法删除测试也按预期通过。

#### 拓展思考

要让 RR 支持优先级，提示词需先说明优先级如何影响调度。若采用多级队列，应明确每级内部按 RR 轮转、跨级选择规则、时间片配置、优先级变更时的队列迁移、唤醒进程的插入位置和防止低优先级进程饥饿的策略，并为这些行为指定测试。当前 RR 使用单一队列，不含每 CPU 队列、跨核唤醒或负载均衡；`local_intr_save()` 只能保护本 hart，不能单独保证多核并发安全。多核扩展还需定义锁、进程迁移、重调度通知及并发测试。

#### RR 的优缺点与时间片影响

RR 的优点是实现简单，不需要预先知道进程总运行时间；持续可运行的进程按队列顺序轮流获得 CPU。缺点是调度不区分进程优先级和运行需求，响应时间会受前方进程数量影响。时间片过大时，进程连续运行更久，交互响应变慢，行为接近先来先服务；时间片过小时，上下文切换变频繁，切换开销占比增加。课程设置 `MAX_TIME_SLICE=5`，按当前时钟间隔约 10 ms 估算，完整时间片约为 50 ms；主动让出或阻塞会缩短实际连续运行时间。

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

请在 `kern/schedule/default_sched_stride.c` 的 `//lab6 function3 YOUR CODE` 位置实现 Stride 调度类的 `proc_stride_comp_f`、`stride_init`、`stride_enqueue`、`stride_dequeue`、`stride_pick_next`、`stride_proc_tick`，并定义全局 `stride_sched_class`，其名称为 `stride_scheduler`。根据 `lab6_stride` 和 `lab6_priority` 维护调度顺序。只填写该文件的 Lab6 实现，不修改公共头文件、RR 实现或通用调度框架。

[RELY]

`struct run_queue` 有 `lab6_run_pool`、`proc_num` 和 `max_time_slice`；`struct proc_struct` 有嵌入式 `lab6_run_pool`、`lab6_stride`、`lab6_priority`、`rq`、`time_slice` 和 `need_resched`。可使用 `skew_heap_init()`、`skew_heap_insert()`、`skew_heap_remove()`、`le2proc()` 和 `assert()`。课程的堆比较函数约定必须依据 `skew_heap.h` 核对返回值方向。

[GUARANTEE]

函数签名、类名和公共结构不变。斜堆操作后写回根指针；入队、出队时正确维护节点、`rq` 和 `proc_num`。`pick_next()` 空队列返回 `NULL`；非空时取当前最小 stride 进程并按优先级更新 stride，随后由框架立即出队。算法不直接切换进程。

[SPECIFICATION]

初始化空斜堆和队列计数，并设置最大时间片。入队校验进程尚未在队列中，修复无效时间片后插入斜堆；出队删除指定节点并重置节点状态。每次选中进程后按 `BIG_STRIDE / priority` 增加 stride；优先级 0 按 1 处理，步长最小为 1。使用无符号算术处理 32 位回绕，比较器返回堆接口要求的 -1、0 或 1；说明并遵守半区间比较成立的前提。时钟 tick 递减正时间片，耗尽时置 `need_resched`。验证空队列、节点维护、时间片、边界优先级、回绕及 `priority.c` 中不同优先级进程的运行比例。


#### 实现迭代过程

提交记录显示 Stride 文件以课程斜堆接口和 PCB 字段实现，使用 `-std=gnu11 -Wall -Wextra -Werror` 编译。宿主测试包括优先级 1 至 5 的五个进程运行 1500 次，实际计数为 `100, 200, 300, 400, 500`，并检查空队列、时间片耗尽和 32 位回绕。该结果是 宿主侧测试，不是 QEMU 运行计数。

### Challenge

| 项目 | 实现内容 | 验证 |
|---|---|---|
| Challenge 1 | FIFO、SJF 两个调度类；支持 SCHED=fifo 与 SCHED=sjf。另提供 FIFO/SJF/RR 固定 workload 指标比较。 | 新增调度类接口测试与 workload 脚本；结果见下表。 |
| Challenge 2 | CFS 风格调度类；支持 SCHED=cfs，采用虚拟运行时间及权重时间片。 | 新增调度类测试；优先级 1:2 的 6000 tick 测试结果为 1998:4002。 |

完整提示词见 [prompt.md](./prompt.md)。

#### FIFO 与 SJF 的实现

FIFO 在 basic_sched.c 中使用就绪队列尾插、队首选择，不因时钟 tick 抢占；进程阻塞、退出或主动让出 CPU 后，调度器再选择队首任务。它适合顺序批处理且任务长度接近的负载；长任务会让后续短任务等待，交互响应差，也可能造成队首阻塞。

SJF 使用历史 CPU burst 估计值排序。进程每次运行期间累计 tick；重新入队时用 estimate = (3 * old_estimate + observed_burst) / 4 平滑更新估计值。队列按估计值从短到长排序，同估计值保持 FIFO 次序；时间片耗尽时重新选择，因此这是按 burst 估计并在时间片边界重选的 SJF。它可降低已知短任务的平均等待与周转时间，但估计偏差会影响次序，长任务也可能饥饿。

#### CFS 风格调度器

cfs_sched.c 使用按 lab6_vruntime 排序的有序链表，选择虚拟运行时间最小的任务。每个 tick 按 1024 / priority 增加虚拟运行时间；较高优先级任务的增量较小，因此长期获得更多 CPU。时间片按 20 tick 目标延迟和 priority / total_weight 分配，最少为 1 tick；新任务从运行队列的 min_vruntime 起步。它沿用 sched_class 五个接口，不改变通用框架调用方式。

此实现适配 Lab6 的单核、整数优先级与 tick 调度接口，借鉴 CFS 的虚拟运行时间和加权公平思想；它不是 Linux 内核完整 CFS 的逐项复刻，不包含红黑树、nice 权重表、SMP 负载均衡或 Linux 的完整调度实体层次。

#### 定量实验与适用范围

以下指标来自独立离散算法模拟：SJF 使用已知 burst，RR 使用 2 tick 时间片；它们用于解释算法取舍，不是 ucore 内核调度类的实测指标。内核 SJF 使用历史估计，RR 使用 MAX_TIME_SLICE=5，二者与模拟条件不同。

tools/sched_policy_bench.py 使用 workload A(到达 0, CPU 8)、B(1,2)、C(2,1)、D(3,4)，RR 时间片为 2 tick。脚本比较平均响应、等待和周转时间：

| 算法 | 平均响应时间 | 平均等待时间 | 平均周转时间 |
|---|---:|---:|---:|
| FIFO | 5.75 | 5.75 | 9.50 |
| SJF | 5.50 | 5.50 | 9.25 |
| RR（quantum=2） | 1.75 | 4.00 | 7.75 |

这组到达时刻下，RR 的平均响应时间最低；SJF 相比 FIFO 略降平均等待和周转时间。该结果适用于表中这组短任务负载：FIFO 适合顺序批处理，SJF 适合 burst 可估且需降低平均等待的负载，RR 更适合强调响应的交互负载。SJF 可能饥饿长任务；RR 的小时间片会增加切换频率。

tools/host_sched_test.c 直接编译调用新增的 FIFO、SJF、CFS C 调度类。CFS 对两个持续就绪进程进行 6000 tick 测试，优先级为 1:2，累计 CPU tick 为 1998:4002，比例 2.003，符合权重比例并带有有限时间量化误差。执行方式为 make host-test 和 make policy-bench。

---

## 五、测试与验证

### 课程评分

在虚拟机中执行 `make grade`，RR Scheduler、Stride Scheduler 与输出检查均为 OK，最终结果为 `Total Score: 60/60`。本次评分截图如下：

![最新 make grade 结果：60/60](./images/grade-latest.png)

课程评分验证 RR、Stride 的规定接口与 priority 程序输出；FIFO、SJF、CFS 的实现另由扩展接口测试验证，不能仅以课程总分推断其全部行为。

### 运行命令

日常启动直接执行：

```sh
make qemu
```

默认使用 Stride 并运行 hello。Makefile 自动执行 build-hello，不需要手动传入 TESTSTART、TESTSIZE 或每次 make clean。切换调度器可分别执行 `make SCHED=rr qemu`、`make SCHED=fifo qemu`、`make SCHED=sjf qemu`、`make SCHED=cfs qemu`；每条命令独立运行一次。

课程验证使用 `make grade`。扩展调度类接口测试使用 `make host-test`，算法模拟对比使用 `make policy-bench`。这些命令各有用途，无须在每次启动前全部执行。

下图为已保存的 Stride hello 运行结果，显示 `sched class: stride_scheduler`、`hello pass.` 和 `init check memory pass.`。

![Stride 调度器下的 QEMU hello 运行结果](./images/qemu-hello-stride.png)

这张图证明内核在 Stride 调度类下启动并完成了单个 hello 用户程序；单进程 hello 没有展示多个竞争进程之间的轮转。RR 与 Stride 的课程接口检查结果由 `make grade` 截图给出，RR 的长轮转行为另有模块测试记录。

### CFS 调度器运行

执行 `make SCHED=cfs qemu`，启动日志显示 `sched class: CFS_scheduler`，内存检查通过并进入 hello 用户程序，输出 `Hello world!!` 和 `I am process 2.`。

![CFS 调度器启动并执行 hello](./images/qemu-hello-cfs.png)

该截图记录 CFS 调度类接入和用户程序启动；加权公平性由上文的多进程主机侧接口测试验证。

### 模块测试结果

- 模块一：RISC-V 交叉编译记录中 `sched.o`、`proc.o` 通过；`trap.o` 在临时验证副本中补充前向声明后通过。真实 `sched.c` 的主机侧框架检查覆盖 12 组场景，记录结果全部通过。
- 模块二：课程 RR 接口测试通过；宿主侧边界、队列顺序、节点重用和轮转检查通过。宿主测试与目标 QEMU 测试分别记录，不互相替代。
- 模块三：斜堆宿主测试通过，1500 次选择计数为 `100, 200, 300, 400, 500`。
- Challenge 1/2：主机侧 host-test 对 FIFO、SJF、CFS C 实现的队列选择与优先级服务比例测试通过；policy-bench 对固定 workload 计算平均响应、等待和周转时间。
---

## 六、实验总结与收获

### 对操作系统的理解

1. **调度机制与策略分离。** `sched_class` 把初始化、入队、出队、候选选择和时钟处理定义为统一接口；RR 与 Stride 分别实现策略，框架流程无需按算法分支。
2. **就绪队列和进程管理链表用途不同。** `proc_list` 用于管理系统全部进程；RR 的 `run_list` 和 Stride 的斜堆仅保存等待 CPU 的候选进程。运行队列数据结构不能代替全局进程关系。
3. **时间片、抢占请求和上下文切换是三个步骤。** 时钟中断传递 tick，调度类更新时间片并设置 `need_resched`，框架随后选择下一个进程并通过 `proc_run()` 切换。设置标志本身不会完成切换。
4. **RR 与 Stride 的分配依据不同。** RR 按队列顺序轮流运行；Stride 根据优先级调整虚拟运行步长，从而分配不同的长期 CPU 份额。
5. **运行队列更新需要保持不变量。** 入队和出队必须同步维护节点、`rq` 归属和 `proc_num`。断言可以发现重复操作和错误归属，但不能代替调度框架的临界区保护。

本实验实现的是单核调度；未加入每 CPU 独立队列、跨核唤醒和负载均衡。CFS 按 Lab6 约束实现虚拟运行时间和权重比例，没有复刻 Linux 的全部机制。

### AI 协作开发的经验

提示词应列出实际函数签名、字段、接口边界、状态不变量和边界测试。验证时分别记录主机接口测试、算法模拟、QEMU 运行和课程 grade，避免用模拟数据替代内核运行数据。构建流程默认选择 hello，直接执行 `make qemu` 即可启动；指定其他测试程序时使用对应的 build 目标。
