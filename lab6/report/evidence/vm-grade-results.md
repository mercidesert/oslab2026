# 虚拟机课程评分结果

来源：用户于 2026-12-24 提供的两张终端截图。

| 策略 | RR Scheduler | Stride Scheduler | priority 输出 | 总分 |
|---|---|---|---|---:|
| RR | OK | OK | OK | 60/60 |
| Stride | OK | OK | OK | 60/60 |

截图还包含旧验证脚本对独立 `make qemu` 的超时提示。该目标本来是交互式 QEMU，会继续运行而不自动退出；脚本已修正为只以课程 `make grade` 的结果判断自动化验证。grade 得分证明课程规定检查通过，但不证明未显示在截图中的 priority 实际比例计数。
