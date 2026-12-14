# Cortex-M4 固件

[主控说明](../README.md) · [系统流程](../../README.md#软件流程)

Cortex-M4 初始化板级外设并启动 RISC-V。FreeRTOS 任务通过 SPI0 读取 MAX25405 帧，计算光斑位置与旋转、点击事件，处理板载 I²S 语音、OV7692 摄像头、OLED 和五向键。UART3 的 RX 中断也由 M4 处理，UART2 负责和 CH582 交换 HID 状态。

- [src/main.c](src/main.c) 负责初始化、任务和共享内存。
- [src/max25405_port.c](src/max25405_port.c) 负责 MAX25405 采样、积分配置和空场校准。
- [src/camera_test.c](src/camera_test.c) 和 [src/oled_panel.c](src/oled_panel.c) 分别处理摄像头与 SSD1315 菜单。
- [voice/NOTICE.md](voice/NOTICE.md) 记录中文语音模型与前端来源。

从主控目录运行 `build.ps1` 构建合并 ELF，再运行 `flash.ps1` 烧录两核。
