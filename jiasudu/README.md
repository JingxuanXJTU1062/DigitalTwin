# STM32F103C8T6 + IIS3DWB 三轴加速度采集

本机（2026-10-27）请先读 [本机实测与启动](docs/本机实测与启动.md)：已下载固件，但传感器通信尚不稳定，当前未取得有效加速度样本。本机固件目录为 `build-local-lowrate`。

交接、首次安装和更换电脑请阅读 [交付使用说明（含 VS Code 配置）](docs/交付使用说明.md)。

**当前交付入口：低频 Demo v1，请先看 [最终版烧录与录制说明](docs/FINAL_DEMO.md)。VS Code 选择 `STM32: FINAL Low-rate Demo (115200 baud)`，电脑端默认 115200，输出约 833.34 Hz。下文 3 Mbaud 全量配置作为历史/对照模式保留，不用于当前 CH340 低频 Demo。**

本工程只负责采集与数据交付，不包含磨损识别、FFT 或寿命预测。

鲈鱼去内脏刀片采集 Demo：见 [部署与验收步骤](docs/DEMO.md)。当前优先打通传感器、STM32、板载 USB TO UART、电脑原始录制与 CSV 导出链路；采集工具输出实验备注、XYZ 预览与接收验收报告。

## 直接打开 CubeMX 配置

打开根目录 `acquisition.ioc`。文件已用本机 **STM32CubeMX 6.18.1 / DB.6.0.181** 实际加载、生成外设代码并保存规范化，不是待填写的配置模板。
配置的依赖包为 **STM32Cube FW_F1 V1.8.7**，选择 STM32F103C8T6 / LQFP48。

时钟按 **8 MHz HSE 晶体**设定，经 PLL ×9 得到 SYSCLK/HCLK/PCLK2 = 72 MHz，PCLK1 = 36 MHz。
如果实际板卡的晶振不同，必须同步调整 `.ioc`、`Core/Src/board.c`、`Core/Inc/stm32f1xx_hal_conf.h`，重新生成参考代码并重新编译。

接线及外设设置：

- PA4 → IIS3DWB CS，推挽输出，上电初始化为高；建议硬件上拉，避免 MCU 复位期间片选悬空。
- PA5 → SPC，PA6 ← SDO，PA7 → SDI。SPI1，4 线全双工，8 位、MSB first、模式 3、软件 NSS。短寄存器访问（负载小于 16 字节，包含 FIFO 状态）使用 /128 = 562.5 kHz；批量传输使用 /16 = 4.5 MHz，保留满速 FIFO 吞吐。启动连续验证 16 次低速身份，并额外验证一次高速身份（失败 -6）。每次换速均在 CS 高、SPI 空闲且禁用时修改 BR，重新启用后保持模式 3 空闲电平；CS 前后加入保守微秒级间隔，不屏蔽中断。acquisition.ioc 与 board.c 初始分频均为 /128；docs/cubemx-reference 是此前 /8 的生成存档。
- PB0 ← INT1，浮空输入、上升沿 EXTI0；传感器为推挽、高有效，FIFO 水位与溢出事件路由至 INT1。上电时不要给 INT1 外加上拉。
- PA9 → USB-UART RX，PA10 ← USB-UART TX，USART1 3,000,000 baud、8N1、无流控。PA10 已配置，当前不实现命令协议。
- SPI1 RX：DMA1_Channel2，very high；SPI1 TX：DMA1_Channel3，high；USART1 TX：DMA1_Channel4，medium。全部为字节宽度、内存递增、普通模式。
- NVIC：SysTick 0；SPI DMA 1；EXTI0 2；UART DMA/USART1 3。USART1 中断用于 HAL 完成 DMA 后的 TC 收尾，不能只启用 DMA 中断。
- PA13/PA14 保留 SWD，关闭 JTAG。PC13 配置低速状态输出，传感器故障时拉低（若板载 LED 低有效则点亮）。
- 传感器 VDD/VDD_IO 使用 3.3 V，与 MCU/USB-UART 共地，并按器件手册放置去耦。禁止使用 RS-232 电平直接接入。

## 代码架构

`Core/Src/board.c` 实现 HAL 时钟、GPIO、SPI、UART、DMA、NVIC 初始化，`main.c` 只调用初始化和前台采集循环，`stm32f1xx_it.c` 负责中断入口。

`Drivers/IIS3DWB/` 是 ST 官方、未经修改的标准 C 驱动。`App/sensor.c` 提供 SPI 适配、WHO_AM_I=0x7B 检查、带超时软复位、三轴输出寄存器读取、FIFO 状态适配和关键配置回读。短寄存器事务使用 HAL 轮询；FIFO 批量事务通过 HAL SPI TxRx DMA，前台有界等待，UART DMA 与中断继续运行。

`App/acquisition.c` 是独立 FIFO 连续采集模块：128 条 FIFO 记录为一块、前后读取溢出状态、保留原始 7 字节记录和顺序；`App/transport.c` 使用 8 槽固定发送队列；`App/protocol.c` 实现明确的小端字段与 CRC-32。无 RTOS、无动态内存，采集路径无打印或浮点单位转换。

`App/config.h` 集中保存量程、ODR、FIFO 水位和标定参数。默认 ±16 g、26,667 Hz 标称 ODR、3 轴启用、6.3 kHz 低通路径、BDU/自增、连续 FIFO、时间戳每 32 个样本入 FIFO。传感器 ODR 只支持关机/26.7 kHz，本工程不假设可设置任意较低 ODR。
默认标定 ID=0、bias=0、gain=1，表示**使用标称灵敏度、尚未实测标定**。改变配置需重新编译，并开始新的记录文件。

`tools/stream.py` 可录制完整二进制串口流，并离线导出原始 XYZ、m/s²、分段时间轴、FIFO 时间戳和状态记录。

## 带宽和资源

XYZ 原始有效数据约 `26667 × 6 = 160002 B/s`。115200 baud 的 8N1 容量只有 `115200 / 10 = 11520 B/s`，无法完整传输。

本方案保留 FIFO 标签及每 32 个样本的时间戳，记录率约 `26667 × 33/32 = 27500.34 entries/s`。每条 7 字节，每 128 条加 68 字节帧头/CRC，再加每秒元数据与 10 Hz 状态帧，约 **208 kB/s，即约 2.08 Mbit/s 的 8N1 线路带宽**。
3 Mbaud 理论容量为 300 kB/s，占用约 69.3%；在 PCLK2=72 MHz 时 BRR=24，可精确分频。此计算只证明理论余量，USB-UART 桥和电脑必须通过实际持续接收测试。

每块 128 条 FIFO 记录拆成 8 次 SPI 事务，每次 16 条（112 字节负载及 1 字节地址），各自拉高 CS 后重新从 TAG 地址读取。4.5 MHz 时总纯线路耗时约 1.607 ms，另有 CS 间隔和 HAL/DMA 软件开销；每段 DMA 等待上限 3 ms。帧格式仍为 128 条原始记录，保持顺序，失败不重读已弹出的条目，而是标记间断并恢复。水位 128 条约 4.65 ms，不能把发送队列当成长期存储。分段方案针对长连读中途标签失效做对照，可靠性及整体吞吐仍需硬件验证。

当前按用户选择保留 `APP_SPI_USE_DMA=0` 的 4.5 MHz 阻塞分段读取，短寄存器访问仍为 562.5 kHz，USART1 使用 DMA。该版本短时实测 730 块中 3 块类型异常（约 0.41% 坏块比例，不等于总丢样率），用户接受在此条件下继续。异常块仍拒绝，保留 FLAG_BAD_TAG、分段、溢出及 SPI 错误记录；不得把分段数据当作全程连续。阻塞模式吞吐余量与更长时间运行仍需实测。

链接脚本严格使用 **64 KiB Flash、20 KiB RAM**，不依赖部分板卡非标的 128 KiB Flash。8 槽发送队列约 7.5 KiB，SPI TX/RX 缓冲共 226 B，FIFO 工作缓冲 896 B；栈静态保留 4 KiB，无堆。最终占用见 `docs/VALIDATION.md`。

## 编译

Windows 安装 ARM GNU Toolchain、CMake、Ninja 后执行：

```powershell
.\tools\build.ps1
```

脚本优先使用 PATH，也可自动发现本机 STM32Cube 工具包。通用命令：

```powershell
cmake -S . -B build-release -G Ninja '-DCMAKE_TOOLCHAIN_FILE=cmake/arm-none-eabi.cmake' '-DCMAKE_BUILD_TYPE=Release'
cmake --build build-release
python tools/check_config.py --reference docs/cubemx-reference
python -m unittest discover -s tools -p test_stream.py -v
```

输出 `acquisition.elf`、`.hex`、`.bin`、`.map` 与 `build_id.txt`。构建 ID 来自源文件、传感器驱动、`.ioc`、链接脚本的内容摘要，并随元数据发送。

工程的 CMake 和 `board.c` 是手工维护的实现；CubeMX 生成的外设参考代码位于 `docs/cubemx-reference/`，不参与构建。
**重新 Generate Code 时请选择独立目录**，避免 CubeMX 替换已实现的根目录 CMake/main/中断代码。修改 `.ioc` 后，需把外设改动同步进 `board.c` 并运行一致性检查；只有在原始配置下检查通过，不能把检查脚本视为任意修改的自动同步器。

## 采集和 CSV

```powershell
python -m pip install -r tools/requirements.txt
python tools/stream.py capture --port COM5 --output run001.bin --seconds 60
python tools/stream.py decode run001.bin run001_csv
```

先开始电脑端录制再复位 MCU，便于包含会话初始元数据；元数据每秒重复。录制工具不打印逐样本信息，不做在线 CSV 转换，优先顺序写入原始字节。已存在的输出文件/目录会被拒绝覆盖。

解码输出：

- `samples.csv`：原始 int16 XYZ、校正后的 m/s²、样本/记录序号、固件数据段、电脑端连续段、时间依据、异常标志及诊断读取时刻。
- `timestamp_anchors.csv`：传感器原始时间戳、连续段内回绕扩展值、原始 TAG、记录位置与下一条已知样本序号。
- `events.jsonl`：所有帧的状态、帧序号缺口、元数据、SPI/UART/队列/FIFO 异常。
- `manifest.json`：原始文件 SHA-256、配置、标定、MCU UID、固件 build ID、坏 CRC/跳过字节/尾部残帧数量、时间策略。

单位换算：`a = (raw - bias_lsb) × gain × sensitivity_ug_per_lsb × 9.80665e-6`。
±16 g 时灵敏度为 488 µg/LSB。raw XYZ 始终保留；不扣除重力、不转换安装坐标系、不执行磨损分析。

## 时间与异常语义

**FIFO 读取时刻不等于采样时刻。** 帧内 `read_tick_ms` 是 MCU 读取/组帧诊断时刻，不能用它作为每个样本的采样时间。
CSV 的 `t_segment_est_s` 仅为连续段内从零开始的**标称 ODR 相对时间估计**；列 `time_basis` 明确标识这一点。不是绝对墙钟时间，也不声称是校准后的真实采样时刻。

IIS3DWB 原始时间戳按 25 µs 标称刻度保存，每 32 个样本生成一条；保留 TAG_CNT 和完整记录位置。时间戳与 XYZ 的精确相位关系尚需结合实测核对，所以当前工具将锚点独立导出，不把 FIFO 邻接关系擅自当成精确采样配对。
`INTERNAL_FREQ_FINE` 和实际配置寄存器也会发送，为后续修正 ODR/时间戳时钟提供依据；当前导出不自动应用该修正。若要仿真使用高精度绝对时间，仍需完成时钟标定和时间锚点关联验证。

`sample_seq` 为软件成功读取的 XYZ 顺序，包含已知软件队列丢弃的 XYZ；硬件 FIFO 丢失的数量未知时，不假装有精确的全局采样序号。`entry_seq` 同样统计成功读取的完整 FIFO 记录。
硬件溢出、SPI 异常、异常标签会丢弃不可靠读取块并重建 FIFO，增加固件 segment。队列满时继续清 FIFO，精确统计该完整块内丢弃的 XYZ 并增加 segment。FIFO 重置中额外丢弃的样本数量未知，仅以缺口标识。
UART 错误或超时终止当前帧，记录错误并增加 segment；电脑用 CRC、帧序号、记录/样本序号检测链路丢帧并重新划分连续段。

异常标志和计数是会话内累计/粘滞状态，不能把每个带标志的帧都计为一次新故障。硬件溢出计数是检测到的溢出/恢复事件数，不是丢失样本数。计数器为 uint32，极长运行需处理回绕。
尾部不足 128 条记录在突然断电时可能未输出；当前没有 STOP/尾部刷新协议。用于仿真前请检查 manifest 和 events，不要跨断点合并成虚假连续轨迹。

## 仍需硬件验证

1. 确认 MCU 型号、8 MHz 晶振、3.3 V 电平、接线与传感器焊接；WHO_AM_I 必须为 0x7B。
2. 逻辑分析仪核对 SPI mode 3、初始化 562.5 kHz / 采集 4.5 MHz、CS、FIFO 连读地址回绕、INT1 水位、DMA 完成中断，以及 ODR/FIFO 配置回读。
3. 在 3 Mbaud 下持续运行至少 60 秒，再延长到实际工况时长；检查无序号缺口、无 CRC 错误、无 FIFO 溢出/软件丢弃，并测量最坏服务延迟、CPU 占用和实际栈余量。
4. 故意降低接收能力/暂停采集处理/注入 SPI 故障，验证缺口、重建 FIFO 和计数报告；UART 没有硬件流控，电脑或 USB 桥丢字节必须靠帧/CRC 检出。
5. 静态六面标定与已知振动输入核对比例、零偏、轴方向、量程饱和；记录传感器实体编号、标定 ID、安装方式、刀片工况和采集文件对应关系。
6. 验证 timestamp TAG_CNT 对应的 XYZ 相位、25 µs 时钟、回绕与 `INTERNAL_FREQ_FINE` 修正，再决定如何生成校准时间轴。

官方来源与一个已发现的 FIFO 数量掩码问题见 `docs/DEPENDENCIES.md`；帧字段定义见 `docs/PROTOCOL.md`。
