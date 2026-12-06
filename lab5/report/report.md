# 实验报告

## 实验基本信息

| 项目 | 内容 |
|---|---|
| 实验名称 | Lab5：用户程序（系统调用、ELF 装载与进程生命周期） |
| 小组成员 | 2512163-李思翰、2512436-郭睿彤、2512130-刘婕 |

### 小组分工

| 成员 | 负责模块 |
|---|---|
| 2512163-李思翰 | 模块一：trap 入口/返回、异常分派、系统调用及九个 sys_* 接口 |
| 2512436-郭睿彤 | 模块二：PCB 初始化、内核线程、用户 ELF 装载、exec、init_main 和 do_wait |
| 2512130-刘婕 | 模块三/四：地址空间复制、fork、exit/yield/kill；前序回填、合并审查、报告及提示词整理 |

### 实验报告分工

报告按上述模块责任归属整理；公共环境、测试说明、原理联系及合并修订由刘婕汇总。最终代码中的整合修订标明 2512130，保留 A/B 原始任务归属。提示词见 [prompt.md](prompt.md)，实际运行证据见第五节。

## 一、实验目的

在 Lab4 内核线程和页表管理的基础上，使程序能够在 U 态执行，通过受控的系统调用进入 S 态使用内核服务；完成 ELF 装载、fork、wait、exit、yield 和 kill。理解用户栈与内核栈、trapframe 与 context、VMA 与实际页表、退出与回收之间的关系，并通过规格、代码审查和运行证据检查实现。

## 二、实验环境

| 项目 | 配置与用途 |
|---|---|
| 调试平台 | VMware Ubuntu |
| 编译器 | `riscv64-unknown-elf-gcc`，用于编译 RV64 内核和用户程序 |
| 模拟器 | `qemu-system-riscv64`，virt 机型、RV64、QEMU 自带 OpenSBI |
| 调试器 | `riscv64-unknown-elf-gdb`；双 GDB 分支另需带调试符号的宿主 QEMU |
| AI 协作 | 使用 Codex 辅助审查合并代码、整理规格、定位调试问题和完善报告 |

## 三、实验整体逻辑分析

启动时先初始化物理页、页表、VMA 与中断，再创建 idleproc 和 initproc。initproc 创建执行 user_main 的内核线程。user_main 选择构建时嵌入的用户 ELF，经 kernel_execve、do_execve、load_icode 建立用户地址空间，最终从汇编 trap 返回路径执行 sret，首次进入 U 态。

用户程序调用库函数时，封装将系统调用号写入 a0，将最多五个参数写入 a1–a5，然后执行 ecall。异常入口切换到内核栈、保存现场，exception_handler 把 epc 加 4 后调用 syscall。syscall 校验编号、执行 sys_* 服务、把结果写回 a0。返回前处理 PF_EXITING 与 need_resched，最后恢复现场并 sret。

fork 在这条路径中建立新的 PCB、内核栈、trapframe 与用户地址空间；父进程取得子 PID，子进程从同一用户指令位置返回 0。exit 释放用户地址空间并留下僵尸 PCB；wait 取得退出码、移除进程关系并释放 PCB 和内核栈。等待、唤醒和调度共同完成生命周期闭环。

## 四、实验内容与实现

### 4.1 前置实验回填

保留 Lab2 的物理内存探测、空闲页分配及页表遍历，Lab3 的时钟与异常现场保存，以及 Lab4 的页映射、线程上下文切换和调度。分配器沿用 Best-Fit 实现；其 name 字符串与本章评测要求保持一致为 default_pmm_manager，不能据此把实际算法称为 First-Fit。

RESTORE_ALL 从只支持内核返回改为支持 U/S 两种返回。U 态运行时 sscratch 保存内核栈地址，S 态执行时为 0。SAVE_ALL 通过交换 sp/sscratch 识别来源，分配 36 个寄存器宽度的现场；RESTORE_ALL 检查保存的 SPP，返回 U 态前设置下一次异常需要的内核栈顶。x2 最后恢复，避免提前丢失现场基址。

### 4.2 功能模块一：用户态系统调用

**负责人：2512163-李思翰**

exception_handler 识别 CAUSE_USER_ECALL，并将 epc 前移 4 字节。ecall 固定为 32 位指令，不能用普通压缩指令的长度处理。非法用户访存、非法指令及用户断点标记 PF_EXITING，由 trap 在返回用户态前结束进程；内核异常打印现场并 panic，避免继续运行损坏状态。

syscall 从 current->tf 读取编号与参数，对编号范围和函数指针同时检查；无效编号返回 -E_INVAL。具体服务对应关系如下。

| 接口 | 实现及关键语义 |
|---|---|
| sys_exit | do_exit(error_code)，成功退出不返回 |
| sys_fork | do_fork(0, 父用户 sp, tf)，保留用户态返回现场 |
| sys_wait | do_wait(pid, code_store)，先验证用户结果缓冲区可写 |
| sys_exec | do_execve，先复制用户参数，再释放旧映像 |
| sys_yield / sys_kill | 转交 do_yield / do_kill |
| sys_getpid / sys_putc | 返回当前 PID / 输出一个字符 |
| sys_pgdir | 遍历当前 mm 的 VMA 和实际 PTE，打印 VA、PA 和权限 |

用户封装使用固定五参数、寄存器约束和 memory clobber。原封装无论实参多少都读取五个变参，且用 sd 将 64 位结果写入 int 类型变量，存在越界写风险；整合后以 a0 寄存器输出转换为 int，各服务未使用的参数显式补零。

本实验 ABI 是 a0 调用号、a1–a5 参数，不使用 Linux RISC-V 的 a7 编号约定。sys_pgdir 的评测只检查用户输出并不能证明内核确实打印页表，因此补上了真实映射输出。

### 4.3 功能模块二：创建并加载第一个用户进程

**负责人：2512436-郭睿彤**

alloc_proc 对 PCB 清零后设置 PROC_UNINIT、pid=-1、内核页表等初值，mm、tf、parent 和兄弟指针不提前绑定。kernel_thread 将函数和参数放在 s0/s1，设置返回 S 态所需的 SPP/SPIE，再复用 do_fork。

load_icode 检查 ELF magic、程序头表边界和每个 PT_LOAD 的文件/内存范围。为每段建立 VMA，根据 ELF 的 R/W/X 设置真实页权限；RISC-V 可写页需要同时具有 R。每页先清零，再仅复制 p_filesz 覆盖的数据，因此 p_memsz 超出 p_filesz 的 BSS 保持为零。入口必须落在可执行 VMA 内。

栈 VMA 位于 USTACKTOP 以下，最低一页不建立物理映射，与 user_mem_check 的栈保护规则一致。加载成功才把新 mm 挂到 current，增加 mm 引用计数，切换 satp 并执行 sfence.vma。用户现场清零，epc=ELF 入口、sp=USTACKTOP、SPP=0、SPIE=1；保留 SUM 供本教学内核在完成 user_mem_check 后访问用户缓冲区。

kernel_execve 在有效的局部 trapframe 上调用 do_execve，再由 kernel_execve_ret 把现场复制到内核栈顶并进入 __trapret。不能在 S 态用普通 ecall 假定会回到 S 态 exception_handler：OpenSBI 环境中 S 态 ecall 是 SBI 请求。首次进入 U 态直接使用汇编返回路径，之后 U 态系统调用才执行 ecall。

do_execve 先校验并保存名称和用户 ELF 数据，避免释放旧地址空间后继续读取旧用户指针。旧 mm 引用归零才释放；加载失败后结束当前进程，避免返回已被销毁的用户映像。set_proc_name 限长复制，避免短字符串被固定读取 PROC_NAME_LEN 字节。

do_wait 对 pid<0 返回 -E_BAD_PROC，对无效 code_store 返回 -E_INVAL；pid=0 扫描任意子进程，其他正 PID 必须确为当前进程的子进程。有子进程但尚无僵尸时进入 PROC_SLEEPING/WT_CHILD，schedule 后重扫；回收时复制退出码、移除哈希和父子链，最后释放内核栈和 PCB。init_main 回收全部用户进程后打印结束信息并调用 sbi_shutdown 结束独立实验镜像；若固件未关机则继续让出 CPU，避免返回线程入口后触发禁止 initproc 退出的 panic。

### 4.4 功能模块三：复制用户进程

**负责人：2512130-刘婕**

do_fork 依次分配 PCB、内核栈和地址空间，复制现场；全部成功后才在临界区分配 PID、加入哈希/进程链及父子链并唤醒。失败路径逆序释放资源，不把半初始化进程暴露给调度器。

copy_mm 对内核线程使用内核页表；CLONE_VM 共享原 mm 并增加引用计数；普通 fork 创建新 mm 和页表，在持有源 mm 锁时执行 dup_mmap。dup_mmap 复制 VMA 范围和 flags，copy_range 为每个有效源页分配新物理页、复制整页数据并保留权限。失败返回后由调用者清理已经建立的映射。

copy_thread 将 trapframe 放在新内核栈顶，子进程 a0=0，context.ra=forkret，context.sp 指向现场。用户 fork 传入原用户 sp；stack=0 的内核线程路径设置独立内核栈和 S 态现场。proc_run 更新 current、satp 后刷新 TLB，再 switch_to，防止不同进程的同虚拟地址沿用旧翻译。

exit_range 回收中间页表前扫描整张表。原代码只检查 VMA 覆盖的一部分条目就判断上级表可释放，可能丢失其他映射或遗漏空表；整合后仅在所有条目均为零时释放，不把 VMA 边界当成页表边界。

### 4.5 功能模块四：退出、让出和终止

**负责人：2512130-刘婕**

do_exit 禁止 idle/init 退出；先切回内核页表再递减 mm 引用，归零时释放用户映射、页表及 mm。保存 exit_code，进入 PROC_ZOMBIE；父进程若以 WT_CHILD 等待则唤醒。所有子进程过继给 initproc，循环必须先推进 current->cptr，再改写被转移孩子的兄弟指针；存在僵尸孩子时唤醒 init。最后 schedule，不释放自己仍在使用的内核栈。

do_yield 设置 need_resched 并返回 0，由 trap 返回前检查触发调度。do_kill 对有效且未退出的目标设置 PF_EXITING，只唤醒具有 WT_INTERRUPTED 的可中断等待；不存在、已标记退出或已经僵尸的目标返回 -E_INVAL。kill 是退出请求，真正资源清理在目标安全进入 do_exit 时完成。

### 4.6 思考题：用户程序何时加载，与常见系统有何区别

本实验构建时先编译用户源文件为 ELF，再借助链接器符号将 ELF 二进制嵌入内核镜像；运行时 user_main 选择其中一个映像，load_icode 才把 ELF 的各段复制到新用户地址空间。因此“构建时嵌入内核”与“运行时装入用户页”是两个不同阶段。

常见操作系统通过文件系统找到可执行文件，在 exec 时解析映像并建立文件支持的虚拟映射，常配合按需缺页和动态链接。本章尚未接入完整文件系统及按需加载，所以使用嵌入 ELF，便于把观察重点放在特权级、地址空间和生命周期。

### 4.7 Challenge：COW 的设计分析

当前提交采用普通 fork 的立即复制；本节分析可选扩展 COW 的设计。COW 实现需要软件 COW 位、共享只读页引用计数、写缺页分配/复制/重映射、父子 TLB 同步和测试。状态可概括为“独占可写 → fork 后共享只读/COW → 写异常 → 写者独占可写”；原本只读的代码页不能因写异常升级为可写页。引用只剩一份时可清 COW 并恢复合法写权限。

Dirty COW 类问题提醒我们：权限检查、页面引用获取、复制与映射提交必须与并发失效同步，不能检查一个页面却最终写入另一个已经改变共享关系的页面。本节从页面权限与引用计数的一致性分析 COW 的实现要求。

## 五、测试与验证

在 VMware Ubuntu 中完成 RISC-V 交叉编译、QEMU 用户程序运行、完整自动评测及双 GDB 调试，结果和截图如下。

整合阶段还对 43 个 C 文件执行宿主 GCC 语法检查，并在独立临时源码副本中检查 tools/inject.py 的注入过程。随后通过目标平台构建和完整评分验证运行结果。

### 5.1 编译、hello 与全量评测

在 Ubuntu 本地构建副本中，依次执行以下命令完成编译、用户程序运行和评分，截图保存在报告同级的 `images/` 目录。

```bash
make clean
make build-hello
make qemu
make grade
make build-forktree
make qemu
make build-waitkill
make qemu
```

| 检查 | 命令 | 实际结果 |
|---|---|---|
| 编译 | make build-hello | 编译、链接完成，生成内核镜像；testbss 故意越界测试产生编译警告 |
| 用户态执行 | make qemu（先 build-hello） | 输出 Hello world!!、I am process 2、hello pass，随后全部用户进程退出、内存检查通过 |
| 自动评测 | make grade | 13 个用例的业务检查与公共检查全部 OK，Total Score: 130/130 |
| 额外生命周期 | make build-forktree / build-waitkill 后 make qemu | 输出进程树及 kill/wait 结果，均完成全部用户进程退出和内存检查 |

grade.sh 的 13 个用例是 badsegment、divzero、softint、faultread、faultreadkernel、hello、testbss、pgdir、yield、badarg、exit、spin、forktest。每项业务输出 7 分、公共自检 3 分，总分 130。公共自检包含三个注入测试以及内存、VMA、时钟初始化输出。

已取得的实际运行证据如下：编译完成至 `ld bin/kernel`；hello 输出 `hello pass.`，并完成全部用户进程退出及 `init check memory pass.`；forktree 和 waitkill 均运行至全部用户进程退出、内存检查通过。forktree 截图保留了进程树输出的末段。

![编译完成；testbss 的故意越界用例产生编译警告](images/01-build.webp)

![hello 完整运行及进程回收、内存检查通过](images/02-hello.webp)

首次评分中 divzero 的业务检查提示缺少 `value is -1.`。修订该用例并在 Ubuntu 虚拟机重新评分后，13 个用例的 `check result` 与 `check output` 全部为 OK，最终结果为 **Total Score: 130/130**。

检查发现原 divzero 用例以 C 表达式 `1 / zero` 测试除零，属于 C 的未定义行为；其生成代码可能被优化，不能保证执行目标机器的除法指令。这说明原用例不能稳定测试预期的机器指令行为。RISC-V 的 DIVW 对零除数规定返回全 1，即有符号值 -1，因此将该用例改为显式内联 `divw`，保留原来的输出和评分条件。在虚拟机中重新编译并运行完整评分后，divzero 的业务检查与公共检查均为 OK。修订没有修改评分标准；满分说明当前评分覆盖范围内的检查通过。

![13 个用例两项检查全部通过，Total Score: 130/130](images/03-grade.webp)

评分脚本的 `check output` 同时要求 `[Test Process Create] PASS`、`[Test Syscall] PASS`、`[Test Process Control] PASS`，以及内存、VMA、时钟初始化输出。本次各用例的公共检查均为 OK，说明三个注入测试及公共初始化检查均满足评分脚本要求。

![forktree 的进程树末段及最终回收、内存检查通过](images/05-forktree.webp)

![waitkill 的 kill/wait 输出及最终回收、内存检查通过](images/06-waitkill.webp)

### 5.2 分支任务：双 GDB 观察 ecall 和 sret

本次使用 exit 用户程序完成双 GDB 调试。客体 GDB 观察用户程序和 uCore；宿主 GDB 附加 QEMU，观察模拟器对异常进入与特权返回的处理。下列数值及截图来自实际操作，地址仅适用于本次构建。

#### 5.2.1 调试准备与问题处理

先执行 `make build-exit` 和 `make debug`，再用客体 GDB 加载 `bin/kernel`，连接 `localhost:1234`。连接前执行助教要求的 `set remotetimeout unlimited`。QEMU 使用 `-s -S`，启动后暂停等待连接属于正常现象。两个终端均进入同一构建目录，避免加载不到 bin/kernel。

加载用户符号 `add-symbol-file obj/__user_exit.out` 后，发现用户和内核均有同名 sys_fork，按名字设置断点会得到两个位置。通过反汇编选择用户地址，最终停在 0x8000f4 的 ecall：前面的指令设置 a0=2（SYS_fork），a1–a5=0；下一条指令地址为 0x8000f8。ecall 本身为四字节，周围部分指令为两字节压缩指令。

宿主 GDB 最初找不到 riscv_cpu_do_interrupt。检查发现 `/usr/local/bin/qemu-system-riscv64` 已被 stripped；随后找到 `/home/moran/qemu-4.1.1/riscv64-softmmu/qemu-system-riscv64`，具有 debug_info 且未裁剪。两个文件 Build ID 均为 `64554040d42d69e003252f24742d28e55ea5a1fa`，因此加载匹配符号并按当前 PIE 加载基址重定位，保留了运行现场。重启进程后 PID、加载基址需重新确认，不能照抄本次地址。

#### 5.2.2 观察 ecall 的异常处理

宿主在 riscv_cpu_do_interrupt 设置断点后继续；客体对用户 ecall 执行 si，宿主命中 `target/riscv/cpu_helper.c:504`。调用栈显示 `qemu_tcg_cpu_thread_fn → tcg_cpu_exec → cpu_exec → cpu_handle_exception → riscv_cpu_do_interrupt`，说明 TCG 执行循环把异常转交给 RISC-V 目标处理逻辑。

在该函数入口，实际读取结果如下。

| 状态 | 实测值 | 含义 |
|---|---|---|
| cs->exception_index | 0x8 | 用户态环境调用异常 |
| env.pc | 0x8000f4 | 触发异常的用户 ecall 地址 |
| env.priv | 0 | 异常发生前处于 U 态 |

![QEMU 异常处理入口：原因号、用户 PC 和原特权级](images/07-qemu-ecall.webp)

查看源码 513–545 行可见：QEMU 区分同步异常与异步中断，选择 medeleg/mideleg 委托信息，再依据原特权级映射 ecall 原因。异常进入负责保存原 PC、异常原因并转入相应异常入口；随后将 epc 前移四字节的是 uCore 的 exception_handler，不是硬件自动跳过 ecall。

从与 Lab2 双 GDB 地址翻译任务的联系看，两者都同时观察客体程序状态与宿主模拟器实现；Lab2 重点是虚拟地址翻译，本次重点是异常委托、特权级和返回地址。从原理上说，TCG 将客体指令转换为宿主执行块，特权操作通过模拟器逻辑维护客体 CPU 状态，并非直接把客体 ecall 当作宿主系统调用。本次沿执行循环与异常处理入口，观察了客体 ecall 到模拟器异常处理的调用关系。

#### 5.2.3 观察 sret 返回用户态

宿主在 helper_sret 设置断点，继续客体执行，命中 `target/riscv/op_helper.c:75`。读取到 `env->sepc=0x8000f8`、`env->priv=1`，表明 CPU 当前仍在 S 态，准备返回 ecall 后一条用户指令。

![helper_sret 入口：返回地址和当前 S 态](images/08-qemu-sret-before.webp)

保存 env 指针后执行 finish，GDB 显示 helper_sret 返回十进制 8388856，即十六进制 0x8000f8；再次读取保存指针的 priv，结果为 0，确认特权级从 S 态变为 U 态。

![helper_sret 执行后：返回目标与特权级变为 U 态](images/09-qemu-sret-after.webp)

finish 后宿主停在动态生成代码中，显示 `??` 不等于客体出错。放行宿主后，用客体 GDB 在 0x8000f8 设置的临时断点进一步核对，实际得到 PC=0x8000f8、a0=0，证明用户程序已经返回 ecall 后继续执行；这次停住的是 fork 的子进程。父进程返回子 PID 是实现语义，本次截图直接证明的是子进程返回零。

![客体实际返回用户指令：PC=0x8000f8，子进程 a0=0](images/10-user-fork-return.webp)

#### 5.2.4 AI 协助与现场演示要点

本次 AI 协助定位了三个实际问题：共享目录下未生成内核导致无法加载符号；用户/内核同名函数导致断点不唯一；安装版 QEMU 符号被裁剪导致无法进行宿主源码调试。处理方法依次是使用 Ubuntu 本地构建副本、按反汇编地址选择用户断点、核对 Build ID 后加载匹配的未裁剪符号。调试中还确认必须区分宿主 GDB 的执行位置与客体 PC，不能将 QEMU 的动态代码地址当作用户程序地址。

依据教师“简单演示讲解关键部分，更多细节放报告”的说明，现场提前完成编译、启动、符号加载和断点设置，再演示两个关键停点：异常入口显示原因号 8、ecall 地址和原 U 态；helper_sret 显示返回地址与 S→U 变化，再用客体 PC/a0 核对实际返回。若要求进一步解释，再展开上述源码与调用栈。

本次调试验证了用户 ecall、QEMU 异常处理和 sret 返回用户态的核心链路；第五节 5.1 同时记录了完整评分 130/130 及 hello、forktree、waitkill 的运行结果。

## 六、实验总结与收获

### 6.1 与操作系统原理的联系

| 原理概念 | 本实验体现 | 联系及差异 |
|---|---|---|
| 保护与系统调用 | U/S 特权级、PTE_U/R/W/X、ecall/sret | 特权切换提供机制，服务参数检查和映射权限才落实策略 |
| 进程与线程 | PCB、内核栈、mm、context、trapframe | 内核线程可没有用户 mm；共享 mm 不等于共享内核栈 |
| 虚拟内存 | VMA、三级页表、fork 页复制 | VMA 描述合法区间，PTE 描述当前映射；本章以提前分配为主 |
| 调度与阻塞 | need_resched、schedule、WT_CHILD | 等待子进程时让出 CPU，退出唤醒后重新检查条件 |
| 资源生命周期 | mm 引用、ZOMBIE、wait 回收 | 退出释放用户资源，回收释放 PCB/内核栈，两个时点不同 |
| 临界区 | local_intr_save/restore | 单 hart 下保护进程链更新；不等价于多核锁机制 |

### 6.2 原理课中重要而本实验尚未完整体现的内容

本章没有完整实现文件描述符继承、文件系统 exec、按需调页与换页、动态链接、POSIX 信号语义、多核同步及完整安全隔离。普通 fork 的立即复制便于理解，但较大的地址空间会增加复制时间与内存占用；COW 可推迟这部分成本，也使页权限和并发状态更复杂。

### 6.3 AI 协作中的问题与修正

| 审查发现 | 原因 | 当前修正 |
|---|---|---|
| 首次 exec 使用 S 态 ecall | 混淆 SBI 与用户系统调用入口 | 有效局部现场 + kernel_execve_ret + sret |
| sys_pgdir 空返回 | 把有限判分输出当作完整功能 | 遍历 VMA/PTE 输出真实映射 |
| 所有 ELF 段统一 RWX | 未把段 flags 落实到 PTE | 按 R/W/X 分别建立权限，保留栈保护页 |
| 用户封装 sd 写 int | 忽略 RV64 存储宽度及变参数量 | 固定参数、寄存器约束返回 |
| 页表回收跨 VMA 错判 | 用部分表扫描推断整个表为空 | 扫描整表后再释放 |
| exec 旧用户指针失效 | 释放旧 mm 后继续读参数 | 释放前复制名称及用户 ELF |
| 地址空间切换缺少 TLB 刷新 | satp 更新不等价于自动清缓存 | 切换后执行 sfence.vma |
| init 返回触发 panic | 线程返回路径自动调用 do_exit | 回收结束后正常关闭实验镜像，失败则保持调度循环 |
| 运行目标含旧磁盘选项 | 沿用其他架构 Makefile | 与 grade 一致使用 virt/OpenSBI/loader |
| divzero 缺少预期输出 | C 除零未定义行为无法保证执行目标除法指令 | 显式执行 divw，完整评分中该用例两项检查均通过 |

整合修订后，完整评分的 13 个用例均通过，hello、forktree、waitkill 完成运行和回收检查，双 GDB 调试记录了 ecall 异常进入与 sret 返回用户态的状态变化。通过本次实验，建立了从用户调用、异常处理、地址空间管理到进程回收的完整执行过程认识。
