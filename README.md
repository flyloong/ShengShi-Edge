# 声势 Edge · 边缘 AI 语音与手势控制器

**向哪边挥手，就发送哪边的方向键。说一声「上、下、左、右」，也能完成同样的操作。** 声势 Edge 是一套基于 MAX78000FTHR 的非接触式四向控制器。它把红外手势和中文短口令转换为 Windows 的 ↑ ↓ ← →，可以只开手势、只开语音，也可以同时启用两路输入。CH582 通过私有 2.4 GHz USB 接收端或 BLE HID 发送按键，支持箭头键的应用可直接接收。

手势判定和语音推理都在板端完成，识别过程无需联网。MAX25405 连续采集 **6 行 × 10 列**红外热力图，固件跟踪亮区的位置，结合轨迹、主轴位移和挥速判断方向，支持自然的弧线挥动，也能过滤过慢的划动和部分回程误触。板载麦克风采集的音频经过能量门、CNN 和二级方向校验，以 **200 ms 音频窗口、10 ms 步进**持续更新判断。双输入模式下，短时间内来自两路的同方向事件会合并，避免一次操作触发两次。

默认积分档下，红外采集实测约 **76 帧/秒**，热力图通过 **921600 baud** 的调试串口逐帧上传。Gesture Studio 能同时显示轨迹、最近手势、最近语音和收键状态，便于调节挥速阈值并观察结果。离开电脑时，也可以用板上的 SSD1315 屏幕和五向键查看状态、切换输入来源和设置安装朝向。

[实机展示](#实机展示) · [使用场景](#使用场景) · [工程目录](#工程目录) · [硬件接线](#硬件接线) · [环境与编译](#环境与编译) · [首次运行](#首次运行) · [软件流程](#软件流程) · [验证与排查](#验证与排查)

## 实机展示

![声势 Edge 硬件原型，包含 MAX78000FTHR、MAX25405、CH582 发送端、OLED 和五向键](docs/images/hardware-prototype.jpg)

*硬件实物。中间为 MAX25405 红外传感器，右侧为 MAX78000FTHR，左侧为 CH582 发送端、OLED 和五向键。*

![Gesture Studio 实机截图，显示红外热力图、手部轨迹、最近手势和语音结果](docs/images/gesture-studio-live.png)

*Gesture Studio 实机界面。左侧显示 6×10 热力图与手势轨迹，右侧保留最近一次「向右挥动」和语音「下」。截屏时接收为 76.1 FPS，界面刷新为 75.1 FPS。*

## 使用场景

- **演示翻页。** 离开电脑操作时，向右挥手或说「右」翻到下一页，向左挥手或说「左」回到上一页，适用于用方向键翻页的演示软件。
- **展台与媒体浏览。** 在支持方向键的相册、展览菜单或数字标牌中，左右切换内容，上下移动选项。可根据展台空间选择手势，或者在不便挥手时改用语音。
- **四向交互原型。** 用标准 HID 方向键驱动迷宫、菜单或教学演示。在 Gesture Studio 中同步观察手势轨迹、语音结果和 Windows 收键，测试不同的传感器朝向和阈值。

## 工程目录

| 工程 | 内容 |
|---|---|
| [MAX78000_GestureHID](MAX78000_GestureHID/README.md) | MAX78000FTHR 主控。Cortex-M4 运行 FreeRTOS，管理光学采样、语音推理、摄像头、OLED 和板间 UART。RISC-V 判断四向挥动、路由手势和语音、调度方向键并处理上位机协议。 |
| [GestureStudio](GestureStudio/README.md) | Windows WinForms 上位机。显示原始热力图、板端轨迹、FPS、最近手势与语音及其时间，支持阈值调整、摄像头抓图、CSV 录制与回放、Windows 收键测试。 |
| [VoiceHID](VoiceHID/README.md) | CH582 发送端、私有 2.4 GHz USB HID 接收端和共用协议。发送端也可直接作为 BLE HID 键盘配对。 |
| [docs](docs/validation.md) | 硬件接线图、软件流程图、验证范围与复测命令。 |

## 硬件接线

需要 MAX78000FTHR、IR Gesture 2 Click（MAX25405）、3.3 V USB 转 TTL 和 CH582 发送板。使用私有 2.4 GHz 时另需一块 CH582 USB 接收板。SSD1315 屏幕和五向按键用于本地交互。数字麦克风和 OV7692 摄像头使用 FTHR 板载器件。

![MAX78000FTHR、MAX25405、SSD1315、五向键和 CH582 硬件接线图](docs/images/hardware-wiring.png)

### 逐线接线表

| 接口 | MAX78000FTHR 信号 / 排针 | 对端 |
|---|---|---|
| SPI0 SCK | P0.7 / J8-11 | Click SCK |
| SPI0 MOSI | P0.5 / J8-12 | Click SDI |
| SPI0 MISO | P0.6 / J8-13 | Click SDO |
| SPI0 SS1 | P0.11 / J4-8 | Click CS |
| 红外数据就绪 | P1.6 / J4-4 | Click INT / MAX25405 INTB |
| 调试 UART3 TX | **P2.7 / J8-15** | USB 转 TTL RX |
| 调试 UART3 RX | **P2.6 / J8-14** | USB 转 TTL TX |
| HID UART2 TX | P1.1 / J8-7 | CH582 发送端 UART1 RX / PB12 |
| HID UART2 RX | P1.0 / J8-8 | CH582 发送端 UART1 TX / PB13 |
| I²C1 SCL / SDA | J4-11 / J4-12 | OLED SCL / SDA |
| 五向键上 / 下 | P2.3 / J8-5，P2.4 / J8-6 | 上、下触点 |
| 五向键左 / 右 | P0.19 / J4-9，P0.9 / J4-6 | 左、右触点 |
| 五向键中 | P3.1 / J4-10 | 中键触点 |
| GND | J8-4 或 J8-16 | Click、电源负极、USB 转 TTL、CH582 发送端、OLED 和五向键公共端 |

- Click 使用独立稳压 **3.3 V**，四颗红外 LED 形成脉冲负载。独立电源正极接 Click 3.3 V 输入，负极与主控共地。SPI0 使用 3.3 V 逻辑、Mode 0、1 MHz。
- 调试 UART3 使用 **921600 baud、8N1、无流控**。Windows 端选择 USB 转 TTL 的实际 COM 号。DAPLink USB 用于烧录。
- CH582 板间链路使用 **2.5 Mbps、8N1、3.3 V TTL**。发送板 PA4 接地后复位使用私有 2.4 GHz，由 USB 接收板接入电脑。PA4 悬空后复位使用 BLE，在电脑配对 `VoiceHID`。
- OLED 使用 400 kHz 的 I²C1，总线探测 7 位地址 `0x3C` 和 `0x3D`。按 OLED 模块标注连接供电并确保 SDA/SCL 上拉到 3.3 V。五向键启用内部上拉，按下时接地。P0.9 与板载存储相关线路共用，当前固件保持 SD 和 QSPI SRAM 片选无效。

## 环境与编译

命令在仓库根目录的 Windows PowerShell 中执行。

| 目标 | 依赖 |
|---|---|
| MAX78000FTHR | CFS SDK 2.3.0，包含 MSDK、ARM/RISC-V GCC、make、Python 和 OpenOCD。[ADI 安装说明](https://developer.analog.com/docs/codefusion-studio/2.3.0/user-guide/installation/install-cfs/) |
| CH582 | Python 3、WCH GCC 和 WCHISPStudio。构建验证使用 `riscv-none-embed-gcc` 8.2.0。[MounRiver Studio 下载](https://www.mounriver.com/download/) |
| Gesture Studio | Windows x64 .NET 10 SDK。运行框架依赖发布版时需要 .NET 10 Desktop Runtime。[.NET 10 下载](https://dotnet.microsoft.com/download/dotnet/10.0) |

### 1. MAX78000 主控

```powershell
$cfsRoot = 'C:\analog\cfs\2.3.0'
powershell -NoProfile -ExecutionPolicy Bypass -File .\MAX78000_GestureHID\build.ps1 -CfsRoot $cfsRoot
powershell -NoProfile -ExecutionPolicy Bypass -File .\MAX78000_GestureHID\flash.ps1 -CfsRoot $cfsRoot
```

构建目标为 `FTHR_RevA`，生成包含两核固件的 `MAX78000_GestureHID/m4/build/m4.elf`。建议将仓库放在简短且无空格的路径，例如 `C:\src\GestureHID`，避免 Windows 上 CFS 打包底层库时命令过长。烧录时连接 FTHR 的 DAPLink USB，脚本通过 OpenOCD 写入、读回校验并复位。也可以在 CFS 中打开 [工作区文件](MAX78000_GestureHID/MAX78000_GestureHID.code-workspace)。

### 2. CH582 发送端和接收端

```powershell
# 改成 WCH 工具链中包含 riscv-none-embed-gcc.exe 的 bin 目录
$env:WCH_TOOLCHAIN = 'C:\MounRiver\MounRiver_Studio2\resources\app\resources\win32\components\WCH\Toolchain\RISC-V Embedded GCC\bin'
python .\VoiceHID\CH582_BLE_Keyboard\build.py --baud 2500000
python .\VoiceHID\CH582_2G4_USB_Receiver\build.py --baud 2500000
```

| 板子 | 烧录文件 |
|---|---|
| 接 MAX78000 的发送端 | `VoiceHID/CH582_BLE_Keyboard/build-2500000/ch582_voice_keyboard.hex` |
| 插电脑 USB 的接收端 | `VoiceHID/CH582_2G4_USB_Receiver/build-2500000/ch582_2g4_receiver.hex` |

按所用板卡的方法进入 USB ISP 下载，在 WCHISPStudio 选实际芯片型号和对应 HEX。接收端构建复用发送端的 WCH 目录以及 `shared/` 中的协议代码，请保留三者的相对位置。只使用 BLE 时，烧录发送端即可。 [CH582 工程说明](VoiceHID/README.md)

### 3. Windows 上位机

```powershell
dotnet publish .\GestureStudio\GestureStudio.csproj -c Release -r win-x64 --self-contained false -o .\GestureStudio\publish-direction
.\GestureStudio\launch-direction.cmd
```

也可在 Visual Studio 打开 [GestureStudio.sln](GestureStudio/GestureStudio.sln)。首次还原项目依赖需要访问 NuGet。复制到另一台电脑运行时，保留整个 `publish-direction` 目录。

## 首次运行

1. 连接 P2.6/P2.7 的 USB 转 TTL。上位机默认打开「方向控制」，选择实际 COM 口和 **921600** 后连接，检查热力图、串口接收 FPS 和热力图绘制 FPS。
2. 移开手后执行「空场校准」，设置 0°、90°、180° 或 270° 安装朝向。手掌留在视野内，沿目标方向快速移动。可以直挥，也可以带自然弧线。
3. 上电默认来源为**手势**，启用**上下左右**和**挥手按键**。旋转、单击和双击可分别勾选，并由上位机显示事件。方向键来源可切换成「语音」或「手势和语音」，随后可说「上、下、左、右」。语音默认均衡，也可选快速、灵敏、严格。
4. 要单独检查 CH582 链路，先点「松键并停用」，再用「测 ↑ / ↓ / ← / →」。让 Windows 收键框获得焦点，查看按下和松开计数。验证后可重新启用输出。
5. OLED 默认显示状态、来源、最近动作与语音、坐标、最大像素及 **70×42** 轨迹区。短按中键打开菜单，上下选择来源或朝向，左右修改，短按确认，长按返回。OLED 和上位机均显示板端已生效的值。

| 可调项 | 默认 | 调整效果 |
|---|---:|---|
| 左右 / 上下最低挥速 | 200 / 200 %视场/秒 | 分轴过滤慢挥，以显示朝向为准。 |
| 反向峰值速度比 | 90% | 同一轴快速接续的反向挥动需达到上一次峰值挥速的指定比例，降低回程误触。0 关闭此条件。 |
| 开始 / 保持追踪 | 400 / 300 | 降低门槛有利于维持弱回波下的轨迹，也会提高对空场噪声的敏感度。保持值应低于开始值。 |
| 红外积分时间 | 25 µs | 实测约 76 帧/秒。50 µs 增加积分和照射时间，实测约 51 帧/秒。切换积分档时移开手，等待重新校准。 |

当前固件在 921600 档逐帧上传红外图。板端采集、串口收帧和 Windows 绘制分别计量。积分档影响传感器采样周期，串口波特率影响可上传的帧数。 [主控调参说明](MAX78000_GestureHID/README.md) · [MAX25405 数据手册](https://www.analog.com/media/en/technical-documentation/data-sheets/max25405.pdf)

## 软件流程

![MAX78000 从传感器和麦克风采样到识别、上报和输出按键的软件流程图](docs/images/software-flow.png)

M4 处理红外追踪、旋转和空中点击，并将位置与时间戳交给 RISC-V。RISC-V 用滑动窗口从主轴位移、连续性、挥速和回程比确认四向划动。语音先通过板端能量门、CNN、二级校验和连续确认，再进入同一个按键队列。

UART3 在同一条调试线上传输红外帧、状态、语音事件和摄像头分块。Gesture Studio 解析并显示板端结果。UART2 独立发送 CH582 按键状态，RISC-V 处理按键时序，CH582 心跳超时松键。

## 验证与排查

| 现象 | 检查 |
|---|---|
| 上位机无热力图 | 确认接的是 P2.6/P2.7 对应的 UART3、921600、收发交叉与共地。再检查 Click 供电、SPI 片选和串口占用。 |
| 有热力图但挥动漏识别 | 先看质心和轨迹是否连续，再核对安装朝向、绝对挥速和反向速度比。 |
| 能显示动作但 Windows 不收键 | 检查输入来源、输出开关和收键框焦点。用诊断键单独确认 UART2、CH582 模式和接收端 USB 枚举。 |
| 说话无结果 | 将方向来源改为语音或手势和语音，检查板载麦克风状态和语音模式。使用 `voice status` 或 `voice test` 核对音频链路和模型自检。 |
| OLED 无显示 | 检查供电、共地、SCL/SDA、上拉和地址，再用 `oled status` 查看状态。 |

[构建结果、实机验证范围与复测命令](docs/validation.md)

## 第三方源码

本整理目录保留构建所需的第三方内容与原有声明。公开仓库发布前，需核实 `MAX78000_GestureHID/m4/gesture/` 的 Maxim 手势库声明、CH582 的 WCH 示例与静态库条款，以及语音代码和模型的再分发范围。仓库根目录尚未指定自有代码许可证。 [中文语音模型来源](MAX78000_GestureHID/m4/voice/NOTICE.md)

