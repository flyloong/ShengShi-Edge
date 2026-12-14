# 动态手势识别故障核查（2026-09-30）

已确认固件缺陷：m4/gesture/gesture.c 的文件级 reset_flag 从未清零。
findCenterOfMass 的同名形参按值传递，原来的 reset_flag = FALSE 仅修改局部副本。
因此每帧均将动态状态重置为 inactive，且以当前图像重置背景，背景相减后最大值接近零，无法超过启动门限 300。
参考解压包 gesture_library_v1p0 中也存在相同代码，不能因为来自参考包就认定运行逻辑正确。

修复：runDynamicGesture 返回后，由 runGesture 清除文件级 reset_flag；删除 findCenterOfMass 内无效的局部清零。
保留首帧初始化，以及 resetGesture 后的重新初始化。没有调低门限或更改供电、SPI、LED 参数。

验证：使用 Visual Studio C 编译器直接编译工程实际算法源码，输入基线 100、峰值幅度 2600 的移动高斯光斑。
上下左右各测试两次，每次重新配置算法；使用默认 MAX25405 参数和 dynamic context。
修复前：8 次均 active=0，最大处理像素 peak=1，无手势。
修复后：8/8 正确识别，active=31 帧，水平 peak=1905，垂直 peak=1877。
此为合成帧算法回归，不代表真实板上手势已验证。
测试入口：tests/run-gesture-regression.ps1；用独立 PowerShell 进程执行（脚本配置本机 MSVC 环境）。

上位机事件队列和 RISC-V 降采样前暂存事件逻辑已检查，未发现阻止所有事件显示的问题。
界面的模式下拉框只是选择值，需要点击“应用模式”；设备真实模式以 status 的 context 为准，dynamic 为 0x107f。

重新烧录后：空场初始化，应用动态模式，再移动手掌进入/穿过/离开视野。
观察算法最大像素和状态是否变化，以及手势日志。状态 0 表示未激活，1 表示动态手势进行中，2 表示旋转中。
这与 status 文本中的 SENSOR state（传感器健康状态）不是同一个状态值。
真实采集的光学信噪比、供电和时序仍需要板上验证；不能由本次软件测试判定它们没有问题。
