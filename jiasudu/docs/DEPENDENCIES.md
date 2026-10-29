# 依赖来源与固定版本

## ST IIS3DWB 标准 C 驱动

- 源码：https://github.com/STMicroelectronics/iis3dwb-pid
- 固定提交：`dbaee0fa79e39267b98b7981dc62385a9077ea93`。
- 发布说明标记 V2.2.2 / 08-Oct-2026。
- 集成文件：`Drivers/IIS3DWB/iis3dwb_reg.c`、`.h`；保留官方 LICENSE、README、发布说明。源码未经修改。
- 许可证：BSD-3-Clause，见该目录 LICENSE。

本次发现：此提交的 `iis3dwb_fifo_status_get()` 将 FIFO level 结果 `& 0x3F`，截断了应保留的 DIFF_FIFO[9:0]。
若用它判断 128 条 FIFO 水位，结果永远小于 64，会导致无法读出及溢出。
`App/sensor.c::sensor_fifo_status()` 因此通过官方 `iis3dwb_read_reg()` 在一次 SPI 事务中读取两字节状态，并独立解析 10 位数量及 current/latched overrun。其他配置、WHO_AM_I、原始 XYZ、FIFO 连读均调用官方驱动。
这项适配层规避是必要的，不应换回原始有问题的状态 helper。也不使用分两次读低/高字节的方法，避免 FIFO 数量跨字节变化造成不一致。

## STM32 HAL / CMSIS

另一个已确认的上游问题：`iis3dwb_fifo_xl_batch_get()` 对 4 位 `bdr_xl` 字段使用 `case 0x10`，而头文件 `IIS3DWB_XL_BATCHED_AT_26k7Hz` 定义为十进制 10（0x0A）。0x10 不可能出现在该 4 位字段，正确配置被默认分支错误报告为未批处理。`sensor_start()` 因此使用官方 `iis3dwb_read_reg()` 读取 FIFO_CTRL3 低 4 位并与枚举 10 严格比较，保留未知字段值以触发配置错误；不修改官方源码，也不忽略配置检查。

- 本机 ST 官方固件包：STM32Cube_FW_F1_V1.8.7。
- 原路径：`C:/Users/毛联轩/STM32Cube/Repository/STM32Cube_FW_F1_V1.8.7`。
- 已复制 HAL、CMSIS core include、STM32F1 device 头文件、system 和 GCC startup 到工程，编译不依赖原电脑固件路径。
- 保留各组件许可证；固件包许可证在 `Drivers/License.md`、`Drivers/Package_license.md`，HAL 条款在 `Drivers/STM32F1xx_HAL_Driver/LICENSE.txt`，CMSIS device 条款在相应目录 `LICENSE.txt`。ARM CMSIS 头文件自带 Apache-2.0 声明。

## 官方技术资料

- [IIS3DWB DS12569 Rev 8](https://www.st.com/resource/en/datasheet/iis3dwb.pdf)：接口时序、ODR、灵敏度、FIFO、时间戳和寄存器。
- [AN5444 Rev 3](https://www.st.com/resource/en/application_note/an5444-iis3dwb-ultrawide-bandwidth-lownoise-3axis-digital-vibration-sensor-stmicroelectronics.pdf)：运行模式、FIFO 和数据时序。
- [ST 官方 FIFO 示例](https://github.com/STMicroelectronics/STMems_Standard_C_drivers/blob/master/iis3dwb_STdC/examples/iis3dwb_fifo.c)：批量读出入口。

## 电脑端

离线解析只用 Python 标准库；串口录制使用 pyserial 3.5。测试使用合成协议输入，不代表真实硬件试验。
