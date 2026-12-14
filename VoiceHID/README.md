# CH582 无线 HID 工程

[返回工程首页](../README.md) · [逐线接线](../README.md#逐线接线表) · [构建与烧录](../README.md#2-ch582-发送端和接收端)

目录沿用原桥接工程名称。MAX78000 给发送端的输入是 HID 按键状态，方向识别项目复用这条链路。

| 子工程 | 源码入口 | 作用 |
|---|---|---|
| `CH582_BLE_Keyboard/` | [hidkbd_main.c](CH582_BLE_Keyboard/APP/hidkbd_main.c)、[voice_bridge.c](CH582_BLE_Keyboard/APP/voice_bridge.c) | UART1 接收状态并回 ACK。复位时读 PA4，选择 BLE 键盘或私有 2.4 GHz 发送。 |
| `CH582_2G4_USB_Receiver/` | [usb_keyboard.c](CH582_2G4_USB_Receiver/APP/usb_keyboard.c) | 私有 2.4 GHz 接收和 USB HID 键盘。接收端插电脑，枚举名为 `VoiceHID RF RX`。 |
| `shared/` | [voice_wire.h](shared/voice_wire.h)、[radio_link.c](shared/radio_link.c) | 键盘状态、帧校验、序号、确认、重传、租约及 RF 两端配置。 |

```mermaid
flowchart LR
    A["MAX78000 UART2<br/>箭头键状态"] <-->|2.5 Mbps / ACK| B["CH582 发送端 UART1"]
    B --> C{"复位时 PA4 接地？"}
    C -->|是| D["私有 2.4 GHz"]
    D <-->|状态包和确认| E["CH582 USB 接收端"]
    E --> F["电脑 USB HID"]
    C -->|否| G["BLE HID · VoiceHID"]
    G --> H["电脑蓝牙"]
```

- 默认板间 UART1 为 2.5 Mbps、8N1，PB12 接收、PB13 发送。改变速率时主控与发送端必须一致；接收端经无线收键。
- 发送设备在状态变化后发包，并以约 50 ms 间隔补发完整状态。断链约 250 ms 后松键。RF 返回的状态可用于观察接收端是否已把 HID 报告交给 USB；上位机收键框用于观察 Windows 应用收到的按下和松开。
- RF 使用固定频率和配套访问地址。两端须使用一致配置，CRC 与序号用于检错、重复处理和顺序判断。
- 发送与接收工程均可通过各自的 `build.py` 构建。使用 WCH GCC 8.2.0；用 `WCH_TOOLCHAIN` 指向包含 `riscv-none-embed-gcc.exe` 的 bin 目录。接收端复用发送端的 HAL、RVMSIS、驱动、库、启动和链接文件，两工程与 `shared/` 按当前位置一起保留。
- 本地审阅版含 WCH EVT 派生代码和库。保留原文件的芯片用途及许可声明。公开分发前按实际 WCH 许可确认源码、静态库和编译结果的分发范围。
