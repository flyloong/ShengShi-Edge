# 验证与复测

[返回工程首页](../README.md)

## 整理后构建

2026-12-13 从发布源码的临时副本重建。主控通过双核链接、IPC 地址、SRAM 分区与 RISC-V 镜像校验。CH582 发送端和 USB 接收端均生成 2.5 Mbps 配置的 HEX，Gesture Studio 完成 Windows x64 发布并通过协议与图像自检。

主控的 43/43 合成红外场景通过，覆盖四向直挥、弧线、慢挥、四种朝向和独立轴向阈值。长积分档时间窗口、HID 队列、反向速度比、点击和双输入路由回归也通过。本次整理没有再次烧录或采集真人数据。

## 实机记录

2026-12-12 在带「上」持续校验的主控固件上，921600 调试串口接收约 75 帧/秒，短时探针无异常帧。板端语音模型自检通过，SSD1315 以 400 kHz 驱动。自检覆盖已知样本，对真人「上」的改进仍需新一轮现场复测。

2026-12-06 的早期固件使用 MAX78000FTHR、MAX25405、CH582 私有 2.4 GHz 接收端和 115200 8N1 调试串口验证。

| 检查项 | 结果 |
|---|---|
| 采样档位 | 25 µs 档读回 `0x03 = 0x24`，参考帧间隔 13.167 ms。50 µs 档读回 `0x03 = 0x26`，板端测得帧间隔 19.889 ms。 |
| 参数 | 两个追踪门槛均可设置和回读，保持门槛高于开始门槛或请求 100 µs 时被拒绝。测试结束恢复 25 µs、400/300。 |
| UART3 | 同一次探针运行收到 298 张热力图、100 条遥测，对应日志中损坏字节、SPI 错误及采集队列丢帧均为 0。 |
| CH582 → Windows | 测试键四个方向均有 CH582 回包，Windows 分别捕获按下和松开。 |
| 光学识别 | 四向直挥、弧线、同方向再触发、慢挥、顺逆时针旋转、四种朝向和独立速度门槛通过合成红外帧验证。真实手势的最远可用距离和不同装配条件下的准确率待现场测量。 |

诊断键从板端直接生成按键状态，用于测通信和 HID。光学识别要用真人挥动和软件合成回归复测。

## 复测命令

从工程根目录运行。合成手势脚本使用 MSVC 14.29 与 Windows SDK 10.0.26100.0。安装位置有差异时，在 `run-gesture-regression.ps1` 开头调整 `$vc`、`$kit` 和 SDK 版本目录。

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\MAX78000_GestureHID\tests\run-gesture-regression.ps1

$studio = (Resolve-Path .\GestureStudio\publish-direction\GestureStudio.exe).Path
$report = Join-Path $env:TEMP 'GestureStudio-selftest.txt'
Start-Process -FilePath $studio -ArgumentList '--selftest', ('"' + $report + '"') -Wait
Get-Content $report
```

串口实机复测前释放调试串口，接入 USB HID 接收端，并按实际端口修改 `$port`。下面的 `python` 指已安装 `pyserial` 的 Python 3，也可替换为完整路径。

```powershell
python -m pip install pyserial
$port = 'COM6'
python .\MAX78000_GestureHID\tools\pad_probe.py --port $port --check-range --check-motion --test-keys --host-keys
```

如需记录真人手势，将手移开等待空场校准，看到 `capture running` 后在规定时间内挥动。记录最后会停用挥手按键并释放串口。CSV 中保存热力图、板端状态及随同采集的 Windows 按键记录。

```powershell
$recording = Join-Path $env:TEMP 'gesture-hands.csv'
python .\MAX78000_GestureHID\tools\pad_probe.py --port $port --enable --host-keys --seconds 55 --capture $recording
```
