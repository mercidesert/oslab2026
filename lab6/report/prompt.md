# Lab6 三人工作内容与提示词归档

本文档保留 A、B 同学交付的原始提示词，并记录本组 C 部分及整合要求。队友原文作为来源材料保留，不能当成 C 的原始聊天记录。

## C（刘婕，2512130）：RR 与集成工作说明

完成 `default_sched.c` 中 RR 调度类五个回调；边界包括空队列、剩余/无效时间片、重复入队和删除、队列计数与节点复用。与 A/B 源码集成后，保留课程接口、原始评分文件和注入规则。`make SCHED=rr ...` 选择 RR，`make SCHED=stride ...` 选择 Stride；切换时强制重编译策略选择对象。宿主机检查必须使用课程实际结构体和两个真实调度实现，并将宿主机结果与尚待虚拟机完成的 RISC-V/QEMU/grade 结果分开记录。

## A 交付：模块一原始提示词

# Lab6 功能模块一 Spec 与完整 Prompt

**负责人：李思翰（2512163）**

本文件给出模块一（调度器框架准备、PCB 初始化更新、时钟中断接入）的完整规格说明（spec）、可直接复用的三段完整 prompt，以及 AI 生成结果的检查点和实际遇到/修正的问题，供最终报告“spec / prompt / bug 与修复”部分直接取用。

---

## 一、模块一 Spec（规格说明）

### 1. 目标

在 ucore RISC-V Lab6 骨架中完成“进程管理与时钟中断接入可替换调度器框架”的准备工作：

1. 更新 `alloc_proc()`：在保留 Lab4/Lab5 PCB 初始化的前提下，初始化 Lab6 新增的调度相关字段；
2. 更新 `interrupt_handler()`：在保留 Lab3/Lab4 其他中断处理的前提下，将时钟节拍交给当前调度类；
3. 补全 `schedule()`：实现与 `struct sched_class` 五个接口、`sched_init()`、`wakeup_proc()` 配套的通用调度流程；
4. 审阅 `sched_init()` 与 `wakeup_proc()` 的现成实现，完成模块一六项分析（见 `模块分析.md`）。

### 2. 涉及文件与唯一归属

| 文件 | 归属 | 本模块动作 |
|---|---|---|
| `kern/process/proc.c` | 公共文件 | 只提交 `alloc_proc()` 完整函数/精确片段，不整文件覆盖 |
| `kern/trap/trap.c` | 公共文件 | 只提交 `interrupt_handler()` 完整函数/精确片段，不整文件覆盖 |
| `kern/schedule/sched.c` | 公共文件 | 补全 `schedule()`；不改 `sched_init/wakeup_proc` 逻辑 |
| `kern/schedule/default_sched.c` | C 刘婕 | 不修改 |
| `kern/schedule/default_sched_stride.c` | B 郭睿彤 | 不修改 |
| `sched.h` / `default_sched.h` / `proc.h` / `list.h` / `skew_heap.h` | 沿用课程定义 | 不新增字段、不改签名 |

### 3. 公共接口约定（与 B/C 对齐）

1. 稳定运行时当前普通进程不在待运行队列中；idle 不进入普通运行队列。
2. `schedule()` 进入临界区，先清 `current->need_resched`；当前普通进程仅当 `state == PROC_RUNNABLE` 时入队，`PROC_SLEEPING`/`PROC_ZOMBIE` 不入队。
3. `pick_next()` 只选择不删除；框架在候选非空时调用一次 `dequeue(next)`；无候选时选择 `idleproc`。
4. `enqueue` 成功后由算法设置 `proc->rq = rq` 并 `proc_num++`；`dequeue` 成功后清 `rq = NULL` 并 `proc_num--`；重复入队应拒绝（算法责任）。
5. 时间片无效（≤0 或超过上限）时算法在入队时补为 `rq->max_time_slice`；`proc_tick` 递减，到 0 置 `need_resched`。
6. 队列操作临界区由框架保证；算法不自行调用 `schedule()` / `proc_run()`。
7. `alloc_proc` 新增初始化：`rq=NULL`、`list_init(&run_link)`、`time_slice=0`、`skew_heap_init(&lab6_run_pool)`、`lab6_stride=0`、`lab6_priority=1`；保留 Lab5 其他初始化；不提前入队。
8. 注入测试使用 `memset` 模拟 PCB，不预设 `state`；算法 enqueue 不应额外要求 `state == PROC_RUNNABLE`。
9. RR 类名 `RR_scheduler`、符号 `default_sched_class`；Stride 类名 `stride_scheduler`、符号 `stride_sched_class`。
10. `sched_init()` 的唯一活动类选择行由 C 在整合时最终确定（默认 RR，切 Stride 时改 `sched_class = &stride_sched_class;`）。
11. 不修改 `Makefile`、`tools/`、评分脚本；源码保留 `lab6` 注释并替换为学号 `2512163`。

### 4. 验收标准

- 三个目标文件用 `riscv64-linux-gnu-gcc` 交叉编译无错误；
- `schedule()` 行为满足：RUNNABLE 入队一次、SLEEPING/ZOMBIE 不入队、idle 过滤、`pick_next` 后框架 dequeue 一次、空队列回退 idle、`next==current` 不切换、`need_resched` 清零、关中断保护与恢复；
- 时钟中断在 `current == NULL` 时不崩；非空时调用 `sched_class_proc_tick(current)`；
- 不破坏前序实验功能，接口与 B/C 实现兼容；
- 最终完整 `make grade` 由 C 在合并 RR + Stride + 前序代码后的共同环境运行。

---

## 二、Prompt 1：更新 `alloc_proc()`（PCB 初始化）

### 完整 prompt（可直接复用）

```text
你是一名操作系统内核开发工程师，正在完成基于 RISC-V 的 ucore 教学操作系统 Lab6（进程调度）的功能模块一。

任务：在 kern/process/proc.c 中，把带有注释
    //lab6 function1-1 YOUR CODE update alloc_proc
的位置替换为完整的 static struct proc_struct *alloc_proc(void) 函数。

背景与要求：
1. 当前 Lab6 骨架中 alloc_proc 函数体缺失。请先以 Lab4/Lab5 的 alloc_proc 为基础补回已有进程控制块初始化，包括：
   state=PROC_UNINIT、pid=-1、runs=0、kstack=0、need_resched=0、parent=NULL、mm=NULL、
   memset(&(proc->context), 0, sizeof(struct context))、tf=NULL、pgdir=boot_pgdir_pa、
   flags=0、memset(proc->name, 0, PROC_NAME_LEN)、exit_code=0、wait_state=0、
   cptr=yptr=optr=NULL。
   函数通过 kmalloc(sizeof(struct proc_struct)) 分配内存，proc 为 NULL 时直接返回 NULL。
2. 在此基础之上追加 Lab6 新增调度字段的初始化，字段定义以 kern/process/proc.h 为准：
   - proc->rq = NULL;                        // 尚未加入任何运行队列
   - list_init(&(proc->run_link));           // 链表节点自环，表示不在队列中
   - proc->time_slice = 0;                   // 入队时由调度类补足时间片
   - skew_heap_init(&(proc->lab6_run_pool)); // 斜堆节点三个指针置 NULL
   - proc->lab6_stride = 0;                  // Stride 累计值从 0 开始
   - proc->lab6_priority = 1;                // 默认优先级 1，避免为 0 导致除零
3. 约束：
   - 不要删除或改写前序实验对其他 PCB 字段的初始化；
   - 不要提前把进程加入运行队列，不要调用 sched_class_enqueue，不要把 state 设为 PROC_RUNNABLE；
   - 不要修改 proc.h 或其他头文件，不要新增字段；
   - 函数为 static，注释标记改为 //lab6 function1-1 2512163 update alloc_proc；
   - 代码风格与文件内已有函数一致（Allman 大括号）。

输出：只给出要替换到 kern/process/proc.c 中的完整 C 代码（包括注释标记），不要输出整份 proc.c。
```

### 对 AI 生成结果的检查点

- 是否只出现一个 `alloc_proc` 定义，签名是 `static struct proc_struct *`；
- 是否保留 Lab5 的所有字段（特别是 `wait_state`、`cptr/yptr/optr`、`pgdir = boot_pgdir_pa`）；
- 是否确实初始化了 `rq`、`run_link`、`time_slice`、`lab6_run_pool`、`lab6_stride`、`lab6_priority` 六个字段，且 `lab6_priority = 1` 而非 0；
- 是否误把进程设置成 `PROC_RUNNABLE` 或调用入队函数（会导致新进程在 `proc_init` 前就进入队列）；
- `#include <sched.h>`、`<skew_heap.h>`（经 proc.h 引入）等依赖是否已由原文件包含，无需额外头文件。

---

## 三、Prompt 2：更新 `interrupt_handler()`（时钟中断接入）

### 完整 prompt（可直接复用）

```text
你是一名操作系统内核开发工程师，正在完成基于 RISC-V 的 ucore 教学操作系统 Lab6（进程调度）的功能模块一。

任务：在 kern/trap/trap.c 中，把带有注释
    //lab6 function1-2 YOUR CODE update interrupt_handler
的位置替换为完整的 void interrupt_handler(struct trapframe *tf) 函数。

背景与要求：
1. 以 Lab3/Lab4 已验证通过的 interrupt_handler 为基础补回：
   - intptr_t cause = (intptr_t)tf->cause; cause &= ~((uintptr_t)1 << 63);（去掉最高位得到异步中断原因号）
   - switch (cause) 处理 IRQ_S_TIMER、IRQ_S_SOFT（打印 "Supervisor software interrupt\n"）以及 default（打印 "Unknown interrupt: cause %d\n" 并 print_trapframe(tf)）。
2. 在 IRQ_S_TIMER 分支完成 Lab6 更新：
   - 调用 clock_set_next_event() 设置下一次时钟事件，使时钟中断持续周期性触发；
   - ticks++ 递增全局时钟计数；
   - 如果 current != NULL，调用 sched_class_proc_tick(current)，把本次时钟节拍交给当前活动的调度类处理；
   - 不要在中断处理函数里直接实现 RR 或 Stride 的时间片逻辑，也不要直接调用 schedule() 或 proc_run()。
3. 重要约束：
   - 必须判断 current != NULL，避免内核启动早期空指针解引用；
   - 删去原有的 if (ticks % TICK_NUM == 0) print_ticks(); 调用：在 DEBUG_GRADE 下 print_ticks() 会于 100 tick（约 1 秒）panic("EOT: kernel seems ok.")，而 Lab6 的 priority 测试需要运行超过 2000 ms（约 200 tick），调用它会导致测试提前终止。print_ticks() 函数定义保留不动；
   - 其他中断原因的处理逻辑不要删除或改写；
   - 不修改 trap.h、sched.c、Makefile 等文件；
   - 注释标记改为 //lab6 function1-2 2512163 update interrupt_handler；
   - 代码风格与文件已有函数一致（Allman 大括号）。

输出：只给出要替换到 kern/trap/trap.c 中的完整 interrupt_handler 函数代码（包括注释标记），不要输出整份 trap.c。
```

### 对 AI 生成结果的检查点

- 是否有 `if (current != NULL)` 保护；
- 是否只调用 `sched_class_proc_tick(current)`，没有写死 `current->time_slice--` 或 `current->need_resched = 1`（普通进程必须交给调度类；只有 `sched_class_proc_tick` 内部对 idle 才直接置位）；
- 是否误保留 `print_ticks()` 调用（Lab6 完整评分场景会因此提前 panic）；
- 是否保留 `IRQ_S_SOFT` 与 `default` 分支；
- 函数依赖的 `clock_set_next_event`/`ticks`/`current`/`sched_class_proc_tick` 是否由 trap.c 已包含的头文件（`clock.h`、`proc.h`、`sched.h`）提供，无需新增头文件。

---

## 四、Prompt 3：补全调度框架 `schedule()`

### 完整 prompt（可直接复用）

```text
你是一名操作系统内核开发工程师，正在完成基于 RISC-V 的 ucore 教学操作系统 Lab6（进程调度）的功能模块一。

任务：在 kern/schedule/sched.c 末尾（当前注释为 //lab4 请补充你在lab4中的代码 的位置）
实现 Lab6 的通用调度函数 void schedule(void)。

已知上下文：
- 文件上方已经定义了 sched_class（指向当前活动的 struct sched_class）、全局运行队列 rq（指向 __rq）、
  以及静态包装函数 sched_class_enqueue(proc)、sched_class_dequeue(proc)、
  sched_class_pick_next()、sched_class_proc_tick(proc)。
- 其中 sched_class_enqueue 已经过滤 idleproc：proc != idleproc 才调用 sched_class->enqueue(rq, proc)。
- sched_class_proc_tick 对 idleproc 直接设置 need_resched=1，对普通进程调用 sched_class->proc_tick。
- struct proc_struct 有 state（PROC_UNINIT/PROC_SLEEPING/PROC_RUNNABLE/PROC_ZOMBIE）、
  need_resched、runs 字段；全局有 idleproc、current、proc_run()。
- 本模块不实现具体调度算法：RR 由 default_sched.c 提供，Stride 由 default_sched_stride.c 提供，
  二者都遵循公共约定：pick_next 只返回候选、不删除节点、不减少 proc_num；候选由框架 dequeue。

要求 schedule() 严格按以下顺序和语义实现：
1. 定义 bool intr_flag; 调用 local_intr_save(intr_flag); 进入临界区（最后 local_intr_restore(intr_flag);）。
2. current->need_resched = 0; 清除本次调度请求。
3. 如果 current->state == PROC_RUNNABLE，调用 sched_class_enqueue(current) 把当前普通进程放回运行队列；
   如果 current 是 PROC_SLEEPING 或 PROC_ZOMBIE，不要入队；不要直接调用 sched_class->enqueue，必须走包装函数。
4. 调用 sched_class_pick_next() 得到候选 next。
5. 如果 next != NULL，由框架调用一次 sched_class_dequeue(next) 把候选移出运行队列；算法 pick_next 不做删除。
6. 如果 next == NULL，把 next 设为 idleproc（空队列兜底）。
7. 执行 next->runs++ 记录运行次数。
8. 如果 next != current，调用 proc_run(next) 完成页表/上下文切换；如果 next == current 不做切换。
9. 保持函数为普通 void schedule(void)，不加 static；保留/替换原注释为 //lab6 function1-3 2512163 schedule；
   代码风格与文件已有函数一致（Allman 大括号）；不修改 sched_init、wakeup_proc 及头文件。

输出：只给出要添加到 kern/schedule/sched.c 末尾的完整 schedule 函数代码（包括注释标记），不要输出整份 sched.c。
```

### 对 AI 生成结果的检查点

- 是否只在 `current->state == PROC_RUNNABLE` 时入队（防止 ZOMBIE/SLEEPING 回队）；
- 是否调用 `sched_class_enqueue` 包装函数（利用其 idle 过滤），而不是直接 `sched_class->enqueue(rq, current)`；
- 是否在 `pick_next` 返回非空时由框架调用一次 `dequeue`，且不会重复 dequeue；
- `next == NULL` 时是否回退 `idleproc` 后再访问 `next->runs`，不会空指针；
- `need_resched = 0` 是否在入队/选择之前执行；
- 是否用 `local_intr_save/restore` 包裹整个临界区；
- `next == current` 时是否跳过 `proc_run`；
- 是否误把算法逻辑（如 Stride 累加、RR 时间片处理）写进 `schedule`。

---

## 五、任务三分析题的辅助 prompt（可选）

用于把六项理解题的分析先让 AI 给出提纲，再由本人核对本地代码后改写（不能直接照抄 AI 结论，必须以实际源码为准）：

```text
请阅读以下 ucore RISC-V Lab6 调度器框架代码和说明：struct sched_class 的五个函数指针、
struct run_queue 的字段（run_list、proc_num、max_time_slice、lab6_run_pool）、
sched_init/wakeup_proc/schedule 的实现、Lab6 init.c 启动顺序以及 Lab5 的 sched.h/proc.h（不含 run_queue 与调度字段，schedule 扫描全局 proc_list）。
请围绕以下六点给出分析提纲，并明确区分“Lab6 骨架已有代码”“本人实现代码”“Lab5 实际代码”：
(1) sched_class 五个函数指针的作用、调用时机及使用函数指针解耦的意义；
(2) 对比 Lab5 与 Lab6 run_queue 的差异，解释为何同时保留链表与斜堆字段；
(3) sched_init/wakeup_proc/schedule 的变化及如何与具体算法解耦；
(4) 从 kern_entry 到 sched_init 完成的内核初始化顺序及原因；
(5) 从时钟中断到 schedule 再到 proc_run 的完整流程图，解释 need_resched 与关中断的作用；
(6) 添加/切换 Stride 算法要改哪些代码、为什么当前框架便于切换。
限制：不要虚构 Lab5 不存在的 run_queue 结构体或字段；所有函数名、字段名以实际代码为准。
```

---

## 六、使用提示词过程中发现/修正的问题（真实记录）

| 编号 | 问题/易错点 | 表现/原因 | 修正方式 |
|---|---|---|---|
| 1 | 保留 Lab3/4 的 `print_ticks()` 周期调用 | `print_ticks()` 在 `DEBUG_GRADE` 下于 100 tick（约 1 s）`panic("EOT: kernel seems ok.")`；Lab6 `priority.c` 需运行 `MAX_TIME=2000 ms`（约 200 tick）才能结束，提前 panic 会导致 `main: wait pids over` 等输出缺失、评分失败 | Lab6 的 `IRQ_S_TIMER` 分支只做 `clock_set_next_event(); ticks++;` 和调度节拍转发，不调用 `print_ticks()`；函数定义保留 |
| 2 | 定时器分支直接调用 `sched_class_proc_tick(current)` 未判空 | 内核启动早期 `current` 尚未建立时若发生时钟中断会解引用 `NULL`；`sched_class_proc_tick` 内部只判断 `proc != idleproc`，对 `NULL` 不保护 | 加 `if (current != NULL)` 保护 |
| 3 | `schedule()` 中无条件入队当前进程 | `do_exit` 后 `state == PROC_ZOMBIE`、`do_wait/do_sleep` 后 `state == PROC_SLEEPING`；若仍入队会让僵尸/阻塞进程留在运行队列被反复选中 | 仅当 `current->state == PROC_RUNNABLE` 才 `sched_class_enqueue(current)` |
| 4 | `schedule()` 直接调用 `sched_class->enqueue` 或手写 idle 判断 | 可能把 idle 放进普通队列，或与包装函数语义不一致 | 统一调用静态包装 `sched_class_enqueue/dequeue/pick_next`，idle 过滤由包装函数集中处理 |
| 5 | 算法 `pick_next` 与框架 `dequeue` 重复或遗漏 | 若算法 `pick_next` 已删节点、框架又 `dequeue` 一次会破坏斜堆/链表和 `proc_num`；若框架不 `dequeue`，被选进程仍留在运行队列，下一轮再次被选 | 按公共约定：`pick_next` 只选，框架在非空候选后统一 `dequeue` 一次；对 Stride 而言删除紧跟键值更新，避免修改后的节点留在堆中破坏堆序 |
| 6 | `schedule()` 顺序写反（先入队再清 `need_resched`，或 `next==NULL` 时先访问 `next->runs`） | 前者语义不清晰；后者空指针崩溃 | 清 `need_resched` → 入队 → `pick_next` → `dequeue` → 判空回退 `idleproc` → `runs++` → 条件 `proc_run` |
| 7 | 未用关中断临界区或忘记恢复 | 时钟中断/唤醒可能在队列操作中途插入修改 `run_list`/斜堆/`proc_num`；直接 `intr_disable` 后不恢复会导致调度返回后中断异常 | 使用 `local_intr_save(intr_flag)` / `local_intr_restore(intr_flag)` 成对包裹 |
| 8 | `alloc_proc` 中把 `lab6_priority` 初始化为 0 或遗漏节点初始化 | 优先级 0 会导致 Stride `BIG_STRIDE / priority` 除零；`run_link` 未初始化/斜堆节点野指针会破坏队列结构 | `lab6_priority = 1`；`list_init(&run_link)`；`skew_heap_init(&lab6_run_pool)`；`rq = NULL`；`time_slice = 0` |
| 9 | 误删 Lab5 已有初始化或提前设置 `PROC_RUNNABLE` | 删字段会使 fork/exec/wait 失败；提前 RUNNABLE/入队会让未初始化完的 PCB 进入调度 | 完整保留 Lab4/5 初始化；保持 `state = PROC_UNINIT`，不调用入队函数 |
| 10 | `interrupt_handler` 里写死 `current->time_slice--` 或 `if (time_slice == 0) need_resched = 1` | 会把调度策略耦合进中断处理，Stride 的 `proc_tick` 无法介入，违背框架解耦要求 | 只调用统一接口 `sched_class_proc_tick(current)` |
| 11 | 补丁生成时原文件末尾无换行导致 `patch` 首个 hunk 失败 | 课程原始 `sched.c` 末尾无 `\n`，直接用 difflib 追加换行会使上下文不匹配 | 用 GNU `diff -u` 生成补丁并在干净原始框架上 `patch -p1 --dry-run` 验证通过；交付源码末尾补换行 |
| 12 | 单独编译 `trap.c` 缺 `exception_handler` 声明 | Lab6 原始骨架的 `exception_handler` 属于 Lab5 回填（由 C 负责），当前文件还没有声明，直接编译报隐式声明错误 | 验证脚本仅在临时副本中加前向声明完成 `trap.o` 语法/编译检查，不修改交付源码；最终合并由 C 回填 Lab5 代码后消除 |

### 验证方式

- 交叉编译：`riscv64-linux-gnu-gcc 15.2.0` + GNU Make 4.4.1，`sched.o`、`proc.o` 直接通过；`trap.o` 在临时副本加前序声明后通过（详见 `verify/compile_check/` 与 `检查记录.md`）；
- 行为验证：`verify/host_sched_test/` 用最小桩头文件在主机 gcc 下编译**真实的 `kern/schedule/sched.c`**，构造 mock `sched_class` 和 mock 进程，覆盖 12 组场景，输出 `host schedule tests: ALL PASSED (0 failures)`；
- 未执行完整 QEMU 运行与 `make grade`：当前仅是课程原始骨架且缺 B/C 模块与前序代码，按分工由刘婕在整合环境执行；不把主机测试当最终评分结果。


## B 交付：Stride 原始提示词

# B 模块规格与完整提示词

目标：只填写 `kern/schedule/default_sched_stride.c` 的 `//lab6 function3 YOUR CODE`，保留该标记并以学号 2512436 替换 YOUR CODE。实现比较器、init、enqueue、dequeue、pick_next、proc_tick 和 `stride_sched_class`。使用现有 `sched.h`、`proc.h`、`skew_heap.h` 接口，不改公用头文件、框架或评分脚本。

请按以下完整约束生成 C 代码：`stride_init` 确定 max_time_slice=MAX_TIME_SLICE、proc_num=0、堆根=NULL；enqueue 拒绝重复入队，修正无效时间片，插入嵌入节点并写回堆根、rq 和计数；dequeue 删除指定节点并写回堆根，重置节点、rq 和计数；pick_next 空队列返回 NULL，否则取堆根对应 PCB，按 `BIG_STRIDE / priority` 增加累计 stride，但不出队；优先级0按1处理、步长至少1；proc_tick 递减正时间片，耗尽后设置 need_resched，不增加 stride；类名固定 `stride_scheduler`，连接五个接口。比较器返回规范 -1/0/1，用无符号差值处理 32 位回绕，注释中明确小于半个模数的跨度前提。`pick_next` 更新堆根键值后，框架须立即 dequeue，期间不再操作堆。不要额外检查 PCB state，因为课程模拟测试不预设 RUNNABLE。

检查：课程注入测试中两个进程 stride 分别为0和100，应先选择0并增加其累计值；移除全部节点后根为NULL。再检查时间片、归属、计数、回绕和优先级比例。
