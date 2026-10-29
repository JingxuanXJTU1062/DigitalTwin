# 实施和验证记录

日期：2026-10-24（Asia/Shanghai）。未连接硬件、未烧录。

## 已完成

1. 从空目录创建 STM32F103C8T6 HAL + CMake 工程。
2. 用 STM32CubeMX 6.18.1-RC2 / DB.6.0.181 实际加载 `.ioc`、生成参考外设代码，并保存 CubeMX 规范化后的 `acquisition.ioc`。
3. `python tools/check_config.py --reference docs/cubemx-reference` 通过。核对芯片/封装、HSE/PLL/APB、SPI 模式/分频/位宽、UART 波特率/格式、DMA 路由/方向/优先级和 NVIC；传感器 CS/INT/SPI/UART 引脚与生成代码一致。F1 UART 固定 16 倍采样，CubeMX 不生成 OverSampling 字段赋值，手写 HAL 显式设置与其含义一致。
4. ARM GNU Toolchain **14.3.1+st.2**、CMake **4.3.1+st.1**、Ninja **1.13.2+st.1** 真实交叉编译、链接并生成 ELF/HEX/BIN。应用及官方驱动启用 `-Wall -Wextra -Werror`。
5. Python 解码测试验证逐字节分包、噪声/CRC 错误后重同步、非法长度、截断尾帧、元数据前数据不猜测单位、XYZ 单位换算、断点分段、会话重启和时间戳回绕；补充运行时传感器恢复失败后保留已有数据的回归测试。
6. ST 官方驱动保持原样；适配层规避 FIFO level 被 0x3F 截断的问题，保留完整 10 位计数及溢出锁存标志。

## 最终编译资源

- FLASH 使用 **12,984 B / 65,536 B（19.81%）**。
- RAM 链接分配 **15,032 B / 20,480 B（73.40%）**，包含 **4,096 B 栈预留**。
- `size`：text 12,952 B，data 32 B，bss 15,000 B（链接器 NOLOAD 栈预留计入 bss；data+bss 为 15,032 B）。
- 未使用动态分配；链接脚本堆为 0，不链接 hosted crt0。栈大小是预留值，尚未通过硬件栈水位测试。
- 构建目录：`build-verified`；build ID：`79a73f3184a510ff60e881b493573449`。
- 最终 `.ioc` SHA-256：`8c87c96b5c2a6eced23d41061083da8fcd94dbed51b4eac35ab23a887ef8b00b`。
- ELF SHA-256：`3e7e77450a6b518e32eb91ac284a50e1c14ede66ede4c1edb9c0f3944f50f0d1`。
- BIN SHA-256：`e3ec2a3ba25029a70c8c587f2d6510fd58b1444ae18b5751e6e61d51377cce66`。

内容发生修改后应重新编译，以上 build ID/哈希不再代表新内容。

## 工具环境限制与检查边界

沙箱内本机 ARM 工具启动出现系统 DLL 重定位错误，放宽沙箱执行本机编译工具后，完成了真实构建。不是仅做 CMake 配置或语法检查。

CubeMX 最初导入手写配置时记录了兼容性提示；本次交付已使用其重新保存的规范化文件。
CubeMX 的 CMake 参考项目生成器在复制 `sysmem.c/syscalls.c` 时还记录了 Windows 路径重复拼接错误；所需的 main/MSP/IRQ/头文件已实际生成并用于比对。
根目录的 HAL+CMake 工程独立构建成功，不使用这些有复制错误的生成器输出，也不依赖 sysmem/syscalls。参考文件不是可单独构建的第二套固件。

一致性检查不是对 CubeMX GUI 所有内部约束的完整形式验证，也不保证用户后续任意更改能自动同步。修改 `.ioc` 后应重新生成参考代码并与实际 HAL 初始化逐项核对。

## 必须在硬件上完成

### SPI 路径优化（2026-10-25）

最新对照：分段 DMA 运行 2,389 块中 175 块出现类型错误；首坏块读取前 129 条、读取后 82 条。分段没有消除异常，不能宣称其修复有效。当前 `APP_SPI_USE_DMA=0` 临时改用 HAL 阻塞收发，保持 16 条/事务、寄存器 562.5 kHz、FIFO 4.5 MHz、UART DMA 和完整性检查不变，用于区别 DMA 与阻塞路径。`sensor_spi_dma_enabled` 应显示 0；`sensor_fifo_max_read_ms` 用于观测阻塞读取每个 128 条块的最大 MCU 计时开销。该对照占用更多 CPU，尚未通过上板持续吞吐验证，不是最终确定的采集配置。切回 DMA 将此宏改为 1 并重新编译。

用户捕获的首个异常块中，TAG[0]=0x21，TAG[1..16] 循环为 0x11/0x12/0x14/0x17，随后出现 0/FA/FB 等不合法类型；这排除了该块仅由奇偶校验规则误判的解释，但不能单独证明电气或软件根因。新对照版本将每个 128 条块拆成 8 个 16 条 SPI 事务，每段重新发送 78h 读地址，保持 FIFO 原始顺序及原有串口帧格式。捕获异常块前后 FIFO 数量与原始状态，供后续判断过读/中途失步。原始数据和错误检查均不放宽；不得将未验证的分段版本宣称为可靠性修复。

该版本 CMake 构建：Flash 14,124 B / 64 KiB，RAM 13,848 B / 20 KiB（含预留 4 KiB 栈）。SPI TX/RX 缓冲由 2×897 B 缩至 2×113 B。需要用户在同样接线下重新烧录验证短事务是否改善标签错误。

- 针对状态字出现 FE7F/FF7F 的实测异常，短寄存器访问单独降到 562.5 kHz；FIFO 批量读取仍为 4.5 MHz。换速只在 CS 高、HAL READY、BSY 清零时执行，不在中断中重配外设。
- 增加 CS 建立/保持/高电平间隔，轮询失败也执行 HAL Abort 清理。通过 `sensor_spi_transfer_errors` 和 `sensor_spi_last_hal_error` 区分 HAL 传输异常与保留位非法回复。
- FIFO 标签按 ST AN5444 检查全 8 位偶校验，坏块设置 FLAG_BAD_TAG、分段并恢复。仅保护标签，不是 XYZ 数据 CRC；`acquisition_diag.tag_parity_errors` 与 `bad_tag_blocks` 可监视。
- FIFO 恢复写入 bypass/batching/stream 后逐项读回，失败停止采集并报告 fault=-5，避免未验证恢复配置继续采集。无效状态不静默重试，真实溢出不被过滤。恢复时快照 valid 清零。
- `tools/test_firmware_guards.py` 对实际固件宏执行 ARM 编译期断言：全部 256 种标签的偶校验，以及已捕获非法/合法状态字；它不模拟 SPI 外设。`tools/test_stream.py` 验证现有离线帧解析。时序、换速和长线可靠性仍须上板。


WHO_AM_I、SPI 时序及 FIFO 自动地址回绕、DMA 中断链、真实 ODR/时间戳相位与时钟精度、持续满速接收、FIFO 溢出恢复、USB-UART 桥在 3 Mbaud 下的稳定性、实际 CPU/栈余量、量程选择/六面标定/安装轴向及振动环境抗干扰，均尚未验证。

当前交付不宣称零丢样实测通过，也不把标称分段时间轴当成绝对校准时间轴。完整硬件检查步骤见根目录 README。

### 最新对照配置

4.5 MHz 阻塞版本实测 730 块中 3 块类型异常，约 0.41%；首坏块读取前 134 条、读取后 132 条，提示软件开销下吞吐余量小，但不能单独证明 DMA 缺陷。现恢复 APP_SPI_USE_DMA=1，FIFO 分频 /32=2.25 MHz，保留 16 条分段、寄存器 /128、所有校验和恢复。8 段总纯线路时间约 3.214 ms，小于 128 条约 4.65 ms 的产生周期，但还需计入软件开销并上板测量 sensor_fifo_max_read_ms。构建 Flash 14,156 B，RAM 13,848 B，仍未通过持续可靠性验证。

### 用户选定配置

用户明确接受当前短时测到的坏块比例，并要求不继续降频。已恢复 4.5 MHz、16 条分段、APP_SPI_USE_DMA=0 的阻塞 FIFO 读取，UART 仍使用 DMA。2.25 MHz DMA 版本未上板验证，不作为当前交付配置。保留所有校验、错误计数、异常块拒绝与间断标记；730 块中 3 块只是该轮观测坏块比例，不是已验证的长期错误率或总丢样率。
