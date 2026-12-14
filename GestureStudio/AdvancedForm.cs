namespace GestureStudio;
public sealed class AdvancedForm : Form
{
    readonly Queue<float> signal=new();
    readonly Label proximity=new() { AutoSize=true };
    readonly Panel graph=new() { Width=570,Height=260,BackColor=Color.FromArgb(16,25,40) };
    public void UpdateSignal(SensorFrame frame) {
        float max=Math.Max(0,(int)frame.Pixels.Max());signal.Enqueue(max);while(signal.Count>240) signal.Dequeue();
        proximity.Text=$"原始最大像素 {max:F0}  ·  正像素总和 {frame.Pixels.Sum(v=>Math.Max(0,(int)v))}\r\n板端旋转角 {frame.Rotation:F1}°  ·  手势 {frame.GestureName}";graph.Invalidate();
    }
    public readonly TabControl Tabs=new() { Dock=DockStyle.Fill };
    public AdvancedForm(Heatmap view,ImageProcessing processing,Func<string,Task> send,Action<bool,bool> feedback,Action reset) {
        Text="高级功能 · PC 图像处理 / 板端手势"; ClientSize=new Size(650,670); Font=new Font("Microsoft YaHei UI",10); Controls.Add(Tabs);
        FlowLayoutPanel Page(string title) { var page=new TabPage(title); Tabs.TabPages.Add(page); var panel=new FlowLayoutPanel { Dock=DockStyle.Fill,AutoScroll=true,FlowDirection=FlowDirection.TopDown,WrapContents=false,Padding=new Padding(12) };page.Controls.Add(panel);return panel; }
        void Note(FlowLayoutPanel p,string text) => p.Controls.Add(new Label { Text=text,Width=585,Height=64 });
        void Option(FlowLayoutPanel p,string title,bool initial,Action<bool> set,decimal? value=null,decimal max=1,Action<float>? update=null) {
            var row=new FlowLayoutPanel { Width=585,Height=38 };var box=new CheckBox { Text=title,Checked=initial,Width=435 };row.Controls.Add(box);
            box.CheckedChanged+=(_,_)=> { set(box.Checked); reset(); };
            if(value.HasValue) { var number=new NumericUpDown { DecimalPlaces=2,Increment=.01m,Minimum=0,Maximum=max,Value=value.Value,Width=95 };row.Controls.Add(number);number.ValueChanged+=(_,_)=> { update?.Invoke((float)number.Value); reset(); }; }
            p.Controls.Add(row);
        }
        var image=Page("图像处理（仅 PC）"); Note(image,"以下选项只改变 PC 显示，不修改 MCU 识别算法或原始 CSV。\r\n估计背景时请移开手，学习稳定后取消“估计”，再启用补偿。");
        Option(image,"持续估计背景偏置（新样本权重）",false,v=>processing.Estimate=v,.5m,1,v=>processing.BiasAlpha=v);
        Option(image,"扣除已估计偏置",false,v=>processing.Compensate=v);
        Option(image,"低通平滑（历史权重，越大越平滑）",false,v=>processing.LowPass=v,.9m,1,v=>processing.LowAlpha=v);
        Option(image,"高通去背景（背景更新权重）",false,v=>processing.HighPass=v,.05m,1,v=>processing.HighAlpha=v);
        Option(image,"弱像素置零（阈值＝最大值 / 除数）",false,v=>processing.Clamp=v,6,100,v=>processing.Divisor=Math.Max(1,v));
        Option(image,"亮区重心 COM（仅统计超过阈值的像素）",false,v=>processing.Center=v,100,32767,v=>processing.Threshold=v);
        var clear=new Button { Text="清除背景 / 滤波历史",AutoSize=true };clear.Click+=(_,_)=> { processing.Reset();reset(); };image.Controls.Add(clear);
        Note(image,"顺序：偏置 → 低通 → 高通 → 弱像素置零 → 重心。\r\n系数按显示帧更新；不同显示帧率下的时间响应会不同。");
        var display=Page("显示 / 反馈");
        var palette=new ComboBox { DropDownStyle=ComboBoxStyle.DropDownList,Width=250 };palette.Items.AddRange(["多色热力图","红色","灰度"]);palette.SelectedIndex=view.Palette;palette.SelectedIndexChanged+=(_,_)=> { view.Palette=palette.SelectedIndex;view.Invalidate(); };display.Controls.Add(new Label { Text="色板 Palette",AutoSize=true });display.Controls.Add(palette);
        var interpolation=new ComboBox { DropDownStyle=ComboBoxStyle.DropDownList,Width=250 };interpolation.Items.AddRange(["X1 原始像素格","X2 双线性插值","X4 双线性插值","X8 双线性插值"]);interpolation.SelectedIndex=0;interpolation.SelectedIndexChanged+=(_,_)=> { view.Interpolation=new[]{1,2,4,8}[interpolation.SelectedIndex];view.Invalidate(); };display.Controls.Add(interpolation);
        Option(display,"显示格线（Show Pixels）",true,v=>view.Grid=v);
        Option(display,"显示光标（PC 亮区重心，需开启 COM）",false,v=>view.CursorVisible=v);
        Option(display,"显示轨迹（PC 重心最近 120 个显示点）",false,v=>view.Trajectory=v);
        bool speak=false,beep=false;
        Option(display,"语音播报手势（使用 Windows 已安装语音）",false,v=> { speak=v;feedback(speak,beep); });
        Option(display,"手势提示音",false,v=> { beep=v;feedback(speak,beep); });
        Note(display,"插值仅改善显示，不增加传感器真实分辨率。光标仅在图内显示，\r\n不会控制 Windows 鼠标。CSV 回放和演示不修改板端设置。");
        var prox=Page("接近强度");Note(prox,"显示原始像素的反射强度趋势，非距离测量。\r\n物体材质、角度、环境光和 LED 占空比都会影响数值。");prox.Controls.Add(proximity);prox.Controls.Add(graph);
        graph.Paint+=(_,e)=> { if(signal.Count<2)return;float[] a=signal.ToArray();float max=Math.Max(1,a.Max());using var pen=new Pen(Color.Turquoise,2);e.Graphics.DrawLines(pen,a.Select((v,i)=>new PointF(10+i*(graph.Width-20f)/239,graph.Height-15-v*(graph.Height-30)/max)).ToArray()); };
        var gesture=Page("板端手势开关");Note(gesture,"勾选后点击“应用动态手势”。这会切换到动态手势模式，\r\n覆盖之前的 Tracking / Linger 模式；主窗口模式预设也会覆盖此掩码。");
        string[] names=["点击","顺时针旋转","逆时针旋转","向左","向右","向上","向下","挥手唤醒"];
        uint[] masks=[1,2,4,8,16,32,64,4096];var boxes=new List<CheckBox>();
        foreach(string name in names) { var b=new CheckBox { Text=name,Checked=true,AutoSize=true };boxes.Add(b);gesture.Controls.Add(b); }
        var apply=new Button { Text="应用动态手势",AutoSize=true };apply.Click+=async (_,_)=> { uint mask=0;for(int i=0;i<8;i++) if(boxes[i].Checked) mask|=masks[i]; await send($"gesture {mask}"); };gesture.Controls.Add(apply);
        var ratio=new NumericUpDown { Minimum=1,Maximum=100,Value=10 };gesture.Controls.Add(new Label { Text="模拟旋钮比例 Gear Ratio",AutoSize=true });gesture.Controls.Add(ratio);
        var analog=new Button { Text="启用模拟旋钮",AutoSize=true };analog.Click+=async (_,_)=>await send($"analog {ratio.Value}");gesture.Controls.Add(analog);
        var digital=new Button { Text="恢复离散旋转（analog 0）",AutoSize=true };digital.Click+=async (_,_)=>await send("analog 0");gesture.Controls.Add(digital);
    }
}
