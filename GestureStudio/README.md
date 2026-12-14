# Gesture Studio 上位机

[返回工程首页](../README.md) · [接线](../README.md#硬件接线) · [复测](../docs/validation.md)

Gesture Studio 是 MAX78000 手势与语音固件的 Windows WinForms 上位机。板端完成识别，PC 显示结果并通过 UART3 读写当前设置。

## 编译与连接

需要 Windows x64 和 .NET 10 SDK。首次编译从 NuGet 还原依赖。也可打开 [GestureStudio.sln](GestureStudio.sln)。

```powershell
dotnet publish .\GestureStudio.csproj -c Release -r win-x64 --self-contained false -o .\publish-direction
.\launch-direction.cmd
```

命令在本目录执行。把发布程序复制到其他电脑时，保留整个 `publish-direction` 并安装 .NET 10 Desktop Runtime。

选择 P2.6/P2.7 上 USB 转 TTL 对应的 COM 口。默认 **921600、8N1、无流控**。连接时协商协议并开启像素流。默认页为「方向控制」。没有硬件时可使用「离线演示」查看界面。

## 常用操作

| 功能区 | 操作 |
|---|---|
| 方向控制 | 设置手势、语音或双输入，切换安装角度，调整横纵挥速和反向速度比，勾选四向、旋转或点击。用测试键和 Windows 收键框验证 HID。 |
| 语音模式 | 选择快速、均衡、灵敏或严格，界面读取固件确认的模式。 |
| 热力图和结果 | 查看红外帧、板端质心与轨迹、最近手势和语音及其时间。拖动热力图和标签页之间的分隔条调整高度。状态栏分别显示接收和绘制 FPS。 |
| 采样与距离 | 调整 25/50 µs 积分和开始/保持追踪门槛，读取板端参数和回波强度。比较回波时可选固定色阶。 |
| 摄像头 | 打开板载 OV7692 窗口，拍摄单帧、连续采集、停止或保存 PNG。完整拼接并校验 64×64 RGB565 帧后显示。相机与热力图共用 UART3。 |
| 录制与回放 | 保存热力图 PNG 或完整收帧的 CSV。新版 CSV 记录 `quarter_turns`，可读取旧版 CSV。 |

## 协议与自检

协议 v2 外层帧以 `A5 5A C3 3C` 开始，包含版本、类型、通道、请求编号、长度和 CRC32。通道 1 是红外帧，通道 2 是相机分块，通道 4 是方向与采样遥测，通道 5 是语音事件。命令应答根据请求编号匹配。损坏帧会被丢弃并重新寻找帧头。 [主控协议和调试命令](../MAX78000_GestureHID/README.md)

```powershell
$report = Join-Path $env:TEMP 'GestureStudio-selftest.txt'
Start-Process .\publish-direction\GestureStudio.exe -ArgumentList '--selftest', ('"' + $report + '"') -Wait
Get-Content $report
```

自检覆盖拆包、粘包、坏帧恢复、RGB565 拼接、方向遥测和 CSV 回放。实机串口测试前先释放 COM 口。
