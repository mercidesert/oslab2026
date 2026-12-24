# B 检查记录

已对照提供的 `sched.h`、`proc.h`、`skew_heap.h`、`tools/test_lab6.c` 核对字段、签名、类名和调用约定。算法文件已完整填写，未改动公共文件。当前材料中的 `proc.c` 前序代码、`sched.c` 的 schedule、RR 文件仍为空，且本机 WSL 不可用，故未执行完整内核构建、QEMU、make grade 或 priority.c 实测。整合者应在补齐公共模块后切换活动类为 `stride_sched_class`，重新构建并记录真实结果。

## 本机独立测试（已执行）
使用 GCC 16.2.0，以原项目 `libs/skew_heap.h` 和最小 PCB/队列接口桩编译实际交付的 `default_sched_stride.c`，命令使用 `-std=gnu11 -Wall -Wextra -Werror`，编译通过。测试覆盖初始化、课程模拟的 stride 0 与 100 选择、累计值更新、时间片耗尽、出队清空、32 位回绕，以及五进程 1500 次选择。实际输出：`PASS count=100,200,300,400,500`。测试桩保存在工作目录 `work/stride_test`，不属于交付代码。内核级 `make grade` 和 QEMU 仍需公共模块整合后执行。
