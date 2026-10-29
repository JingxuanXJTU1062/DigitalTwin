# 点击式电脑接收

鲈鱼去内脏刀片 Demo 的接线、部署、分阶段验收与排障见 [DEMO.md](DEMO.md)。采集窗口支持填写实验备注；结束后显示末个有效 XYZ 数据和验收摘要，每轮另存 capture.json、demo_report.txt 与 demo_report.json。摘要区分收到有效数据和数据质量告警，不将零字节或不可解析字节流显示为成功。

1. 开发板 USB TO UART 接电脑；PA9→RXD、PA10→TXD 的板载跳线按原配置连接。ST-Link USB 仍用于调试；其调试连接不等于数据串口。
2. 开发板上电或继续运行固件。录制期间不要暂停/单步；不要同时用其他串口助手打开同一 COM 口。
3. VS Code 按 Ctrl+Shift+P，选择“任务: 运行任务”，再选 `STM32: Open data capture`。也可在 Windows 文件资源管理器双击根目录 `打开采集工具.pyw`。
4. 点击“刷新串口”，选择实际 USB-UART 设备，首次录制 10 秒。蓝牙标准串口不是本项目的数据端口。
5. 点击“开始录制并导出”。接收阶段仅保存原始字节，完成/手动停止后离线转 CSV，不把 CSV 格式化放在串口实时接收路径上。
6. 点击“打开结果文件夹”。每轮独立保存在 `recordings/日期时间_随机编号/`，包括 `raw.bin` 和 `csv/` 内的 samples.csv、时间戳锚点、events.jsonl、manifest.json。

串口固定 3,000,000 baud、8N1、无流控；本项目已将 pyserial 3.5 安装到 tools/vendor，不修改系统 Python 环境。VS Code 任务使用本机 Python 3.12 的 pythonw.exe。

CSV 的加速度单位为 m/s²，保留三轴原始整数；时间为连续片段内按标称 ODR 推导的相对时间，间断不补样、不跨段拼接。FIFO 读取时刻只作诊断。传感器时间戳另存，当前不宣称已校准的绝对时间轴或精确时间戳与 XYZ 对应。

窗口中的 CRC 错帧、帧序号间断检查电脑接收链路；设备端 SPI/FIFO/标签异常见 events.jsonl 的 flags、segment 和累计计数。电脑端错误为零不能证明传感器采集零丢样。当前用户接受的坏块比例也不是长期总丢样率。

工具已通过隐藏窗口控件初始化、模拟串口保存/转 CSV 与空输入拒绝测试，未完成真实串口接收验证。若只列出蓝牙 COM 口，应先确认 USB-UART 接口、数据线及对应设备驱动。
