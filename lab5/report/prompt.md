# Lab5 提示词与行为规格

本文按最终代码整理可复用的任务规格，是本次审查的规格补全记录。未取得队员早期逐字交互记录，以下不冒充历史原始对话。每项包含四段，函数签名与工程保持一致。

## 模块一：异常返回与系统调用

负责人：2512163；整合修订 2512130

[PROMPT]

请读取并修改真实工程文件 kern/trap/trap.c、kern/trap/trapentry.S、kern/syscall/syscall.c、user/libs/syscall.c，完成本模块。保留前序实现、学号和 lab5 标记，不更改评测规则，不通过固定输出代替功能。先对照头文件与调用者检查接口，再给出变更说明和可运行验收命令；只能把实际执行结果称为通过。

[RELY]

current->tf、trapframe/pushregs、CAUSE_USER_ECALL、SYS_*、do_*、cputchar、get_pte、VMA 链表均使用真实声明。U 态 sscratch 为内核栈顶，S 态 sscratch 为 0；现场为 36*REGBYTES。用户 ABI：a0 编号、a1–a5 参数、a0 结果。

[GUARANTEE]

保持以下接口不变；允许仅在本模块内增加必要 static 辅助函数，不能引入新公共 ABI。汇编宏及全局标签保持调用兼容。

```c
void exception_handler(struct trapframe *tf);
void syscall(void);
static int sys_exit(uint64_t arg[]);
static int sys_fork(uint64_t arg[]);
static int sys_wait(uint64_t arg[]);
static int sys_exec(uint64_t arg[]);
static int sys_yield(uint64_t arg[]);
static int sys_kill(uint64_t arg[]);
static int sys_getpid(uint64_t arg[]);
static int sys_putc(uint64_t arg[]);
static int sys_pgdir(uint64_t arg[]);
```

[SPECIFICATION]

Pre-Condition：入口现场已保存，current 与 tf 对应当前运行进程；系统调用号允许为任意用户值。
Post-Condition：合法服务的结果写回 a0；用户 ecall 的 epc 精确前移 4；非法编号返回 -E_INVAL；用户错误不能导致内核随意访存或整个系统崩溃。
Case：用户/内核来源的 trap 均恢复正确栈；无 mm 时 pgdir 可直接返回，有 mm 时输出实际映射。用户 fork 保留用户 sp。用户非法访问标记退出；内核致命异常打印并 panic。
Requirements：未使用参数补零，不越界读取变参；禁止 sd 写四字节 int；汇编声明真实寄存器输入输出和 memory clobber。首次 kernel exec 不使用 SBI ecall 假充用户调用。

## 模块二：第一个用户进程与等待

负责人：2512436；整合修订 2512130

[PROMPT]

请读取并修改真实工程文件 kern/process/proc.c，完成本模块。保留前序实现、学号和 lab5 标记，不更改评测规则，不通过固定输出代替功能。先对照头文件与调用者检查接口，再给出变更说明和可运行验收命令；只能把实际执行结果称为通过。

[RELY]

proc_struct 含 mm/tf/pgdir、parent/cptr/yptr/optr、exit_code/wait_state；mm_create 初始引用数 0。页表通过 setup_pgdir 复制内核映射。ELF 使用 elfhdr/proghdr、ELF_PT_LOAD 和 ELF_PF_R/W/X。用户区间、栈界限和页大小取真实宏。load_icode、copy_from_user、user_mem_check、exit_mmap 等已有接口按头文件使用。

[GUARANTEE]

保持以下接口不变；允许仅在本模块内增加必要 static 辅助函数，不能引入新公共 ABI。汇编宏及全局标签保持调用兼容。

```c
static struct proc_struct *alloc_proc(void);
int kernel_thread(int (*fn)(void *), void *arg, uint32_t clone_flags);
int do_wait(int pid, int *code_store);
static int load_icode(unsigned char *binary, size_t size);
int do_execve(const char *name, size_t len, unsigned char *binary, size_t size);
static int kernel_execve(const char *name, unsigned char *binary, size_t size);
static int user_main(void *arg);
static int init_main(void *arg);
```

[SPECIFICATION]

Pre-Condition：二进制指针和 size 不可信，用户指针必须在旧 mm 仍有效时检查；内核首次 exec 有可用的内核地址输入。
Post-Condition：合法 ELF 具有分段权限、正确数据/BSS、用户栈和入口；SPP=0，SPIE=1，satp 指向新页表且 TLB 同步；首次返回实际进入 U 态。初始化 PCB 不含垃圾字段。
Case：截断 ELF、非法段范围、不可执行入口返回错误并清理临时映射；旧映像销毁后装载失败则退出，不能回到旧 PC。wait 无子进程返回 -E_BAD_PROC，有存活孩子则睡眠并重扫，僵尸只回收一次。
Requirements：名称和用户二进制在释放旧 mm 前保存；仅复制文件覆盖部分，其余为零；栈最低页不映射；首入场景使用局部有效现场和汇编返回路径。init 回收完成后结束独立实验镜像，固件未关机时继续调度。

## 模块三：fork 与地址空间复制

负责人：2512130

[PROMPT]

请读取并修改真实工程文件 kern/process/proc.c、kern/mm/vmm.c、kern/mm/pmm.c，完成本模块。保留前序实现、学号和 lab5 标记，不更改评测规则，不通过固定输出代替功能。先对照头文件与调用者检查接口，再给出变更说明和可运行验收命令；只能把实际执行结果称为通过。

[RELY]

mm_count_inc/dec 管理地址空间共享引用；setup_kstack/put_kstack、setup_pgdir/put_pgdir 成对。set_links/remove_links 维护 nr_process 和父子关系；hash_proc/unhash_proc 维护 PID 查询。普通 fork 为立即复制，不是 COW。

[GUARANTEE]

保持以下接口不变；允许仅在本模块内增加必要 static 辅助函数，不能引入新公共 ABI。汇编宏及全局标签保持调用兼容。

```c
int do_fork(uint32_t clone_flags, uintptr_t stack, struct trapframe *tf);
static int copy_mm(uint32_t clone_flags, struct proc_struct *proc);
static void copy_thread(struct proc_struct *proc, uintptr_t stack, struct trapframe *tf);
int dup_mmap(struct mm_struct *to, struct mm_struct *from);
int copy_range(pde_t *to, pde_t *from, uintptr_t start, uintptr_t end, bool share);
```

[SPECIFICATION]

Pre-Condition：父现场有效；复制区间页对齐且在用户空间内；源 mm 遍历时保持锁保护。
Post-Condition：父进程返回子 PID、子进程返回 0；PCB/内核栈独立；普通 fork 用户页独立、内容和权限一致；CLONE_VM 共享 mm 并正确增加引用。
Case：没有用户 mm 的内核线程使用内核页表；无效源 PTE 跳过；分配失败不把半成品放进可运行队列，逆序释放所有已获得资源。
Requirements：进程链/哈希更新在临界区；新进程完成初始化后才唤醒；切换页表执行 sfence.vma；释放中间表必须检查整张表，不跨 VMA 误释放。

## 模块四：进程退出、让出和终止

负责人：2512130

[PROMPT]

请读取并修改真实工程文件 kern/process/proc.c，完成本模块。保留前序实现、学号和 lab5 标记，不更改评测规则，不通过固定输出代替功能。先对照头文件与调用者检查接口，再给出变更说明和可运行验收命令；只能把实际执行结果称为通过。

[RELY]

PROC_SLEEPING/RUNNABLE/ZOMBIE、PF_EXITING、WT_CHILD/WT_INTERRUPTED、current、initproc、idleproc、wakeup_proc 和 schedule 使用真实定义；当前进程仍在使用自己的内核栈。

[GUARANTEE]

保持以下接口不变；允许仅在本模块内增加必要 static 辅助函数，不能引入新公共 ABI。汇编宏及全局标签保持调用兼容。

```c
int do_exit(int error_code);
int do_yield(void);
int do_kill(int pid);
```

[SPECIFICATION]

Pre-Condition：current 有效；kill 的 PID 可任意。
Post-Condition：exit 不返回；mm 引用归零后释放，保留退出码和僵尸供 wait 回收；父进程被按需唤醒，孩子全部托管给 init；yield 设置 need_resched 并返回 0。
Case：idle/init 退出触发 panic；无效、已退出或重复 kill 返回 -E_INVAL；可中断睡眠目标收到 kill 后唤醒。
Requirements：释放地址空间前切回内核页表；禁止自行释放正在使用的 PCB/内核栈；托管循环每次推进原孩子链；状态与链更新遵循单 hart 临界区约束。

## 本次迭代与验证原则

本次审查发现并修订 SBI/用户 ecall 混用、空 pgdir 服务、ELF 权限、RV64 用户封装宽度、exec 指针生命周期、页表释放和运行目标参数。详见 report.md 第六节。修订后完成 Ubuntu 中的交叉编译、完整 make grade（130/130）、hello/forktree/waitkill 运行检查与双 GDB 调试，证据见 report.md。当前 fork 采用立即复制，COW 部分为可选扩展设计分析。
