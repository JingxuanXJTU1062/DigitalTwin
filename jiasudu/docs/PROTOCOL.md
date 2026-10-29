# IIS3DWB 采集二进制帧 v1

所有整数为**小端**；XYZ 为有符号 int16；标定 float 为 IEEE754 float32。
禁止直接发送 C struct 的内存作为帧头，固件逐字段编码，避免 ABI/填充差异。

## 固定 64 字节帧头

以下 offset 均从帧头起始算：

- 0..3：ASCII `I3WB` 同步字。
- 4：版本 u8=1；5：类型 u8（1 metadata、2 FIFO、3 status）。
- 6：header_bytes u16=64；8：payload_bytes u16；10：FIFO 记录数量 u16，非 FIFO 帧为 0。
- 12：frame_sequence u32，每入队一帧增加，接收方可检测未收到的帧；MCU 复位归零。
- 16：firmware_segment u32；20：flags u32。
- 24：first_sample_sequence u64；32：first_entry_sequence u64。FIFO 帧表示 payload 首条记录之前已计数的 XYZ/记录数量，其余类型表示当前软件计数快照。
- 40：queue_dropped_xyz u32；44：fifo_overrun_events u32；48：spi_error_events u32；52：uart_error_events u32。
- 56：MCU read_tick_ms u32（SysTick，约 49.7 天回绕），只供诊断；60：保留 u32=0。

帧末尾 4 字节为 CRC-32/ISO-HDLC，覆盖完整帧头及 payload，不含 CRC 本身。
poly reflected=0xEDB88320，init/xorout=0xFFFFFFFF，与 Python `zlib.crc32` 一致。
接收方首先校验版本/长度，再校验 CRC；失败后按同步字重新搜索。同步字可能出现在负载中，只有 CRC/长度共同通过才接受。

flags：bit0=存在未知时长缺口；bit1=检测到 FIFO 溢出；bit2=发送队列丢块；bit3=SPI 错误；bit4=UART 错误；bit5=异常 FIFO 标签；bit6=传感器初始化或恢复失败；bit7=FIFO full 曾出现。
这些都是粘滞状态，计数器/segment 的变化表示新事件。FIFO full 单独出现并不等同于已确认丢样。

## FIFO 帧（type 2）

当前 payload 为 128 × 7 = 896 字节，整帧 964 字节。每条记录为传感器原样返回的 `TAG + DATA[6]`，不压缩、不改轴序。

TAG 的高 5 位为 sensor ID，低 3 位保留 TAG_CNT/奇偶校验信息：

- ID=2：DATA 为 X_L、X_H、Y_L、Y_H、Z_L、Z_H。
- ID=4：DATA 前 4 字节为传感器 u32 时间戳，后 2 字节原样保留。

当前只有加速度和时间戳启用；其他 ID 导致块失效、数据段切换和 FIFO 重建。
没有对 tag parity 作已验证的完整链路保证，SPI 物理链路仍需硬件验证；传输 CRC 保护 MCU 到电脑的字节流，不检测此前发生的 SPI 位错误。

## Metadata 帧（type 1）

payload 固定 120 字节，offset 从 payload 开始：

- 0、4：ODR 分子/分母，各 u32（26667 / 1，标称 Hz）。
- 8：传感器时间戳标称刻度 ns，u32（25000）。
- 12：正向量程 g，u16（16 表示 ±16 g）；14：灵敏度 µg/LSB，u16（488）。
- 16：FIFO 水位 u16=128；18：timestamp decimation u8=32；19：WHO_AM_I u8。
- 20：calibration_id u32，0 表示无用户实测标定。
- 24、28、32：X/Y/Z bias，float32，单位 raw LSB。
- 36、40、44：X/Y/Z gain，float32，无量纲。
- 48、52、56：MCU UID 的三个 u32。注意这是 MCU 标识，不是 IIS3DWB 实体编号。
- 60..75：IIS3DWB 07h..16h 共 16 个寄存器的启动回读。
- 76..107：32 字节 ASCII build ID（内容哈希前 128 位）。
- 108：sensor_status int32；0 成功，负值表示初始化/启动/恢复失败。
- 112：INTERNAL_FREQ_FINE（63h），int8。
- 113、114、115：CTRL8_XL（17h）、CTRL10_C（19h）、CTRL9_XL（18h）回读。
- 116..119：保留 0。

元数据启动时发送一次，此后每秒尝试发送一次。尚未收到元数据的样本不会猜测单位；原始录制仍完整保留，解码工具报告等待元数据而跳过的块。

## Status 帧（type 3）

无 payload。每 100 ms 尝试发送一次，即便传感器初始化失败也报告诊断信息。队列满时元数据/状态尝试可能延后；数据帧中的累计状态同样可供追踪。

## 电脑端时间策略

每个连续段独立计算 `(sample_seq - segment_origin) / nominal_odr`，仅作为带明确依据标签的估计时间轴。
原始 FIFO 时间戳另行导出，同时记录其 FIFO 位置、TAG_CNT 与下一条 XYZ 的软件序号。
**next_sample_seq 是记录位置关系，不是已验证的时间戳配对语义**，不得据此直接宣称该样本发生在 timestamp 时刻。

固件 FIFO 重建后时间戳计数继续运行；只有启动会话时复位。电脑当前只在已知连续段内做 u32 回绕扩展，不跨未知缺口推断回绕次数或间隔时长。
若后续需要跨段准确时间，必须利用保留的锚点、时钟标定及确定的 TAG 时序关系另行重建。
# 低频 Demo v1 扩展（2026-10-27）

新增帧类型 4：6 字节/样本，little-endian int16 XYZ，count=1..32，payload length=count*6。数值是 CIC3 R32 归一化后的整数码，不是传感器原始样本。帧头/CRC 算法不变。

元数据仍为 120 字节：偏移 0/4 的 ODR 分子/分母在低频模式为 26667/32（描述输出率）。偏移 116 是 uint8 仅采集诊断标记，117 是滤波 ID（0 无滤波、1 CIC3 R32），118 抽取因子（低频32），119 阶数（低频3）。旧版最后四字节为零仍可解析。时间戳 tick/批次参数保留内部传感器设置；类型 4 不发送 FIFO 时间戳锚点。

低频模式 sample_seq/entry_seq 均索引滤波后输出样本，不能用来推算内部原始样本数量。断点重置滤波历史，丢弃前三个输出；每个连续段从首个有效输出起生成标称相对时间。输出码满量程灵敏度沿用量程元数据，manifest 与 sample_kind 必须保留滤波语义。
