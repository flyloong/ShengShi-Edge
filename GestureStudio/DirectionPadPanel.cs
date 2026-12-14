namespace GestureStudio;

internal sealed class DirectionPadPanel : FlowLayoutPanel
{
    readonly Label optical = new() { AutoSize = true, Margin = new Padding(7, 4, 0, 4) };
    readonly Label radio = new() { AutoSize = true, Margin = new Padding(7, 4, 0, 4) };
    readonly TextBox capture = new() { ReadOnly = true, Width = 250, Text = "点这里，接收 Windows 方向键" };
    readonly Label host = new() { AutoSize = true, Margin = new Padding(8, 5, 0, 0) };
    readonly FlowLayoutPanel controls = new() { AutoSize = true, WrapContents = true };
    readonly FlowLayoutPanel mapControls = new() { AutoSize = true, WrapContents = true };
    readonly FlowLayoutPanel speedControls = new() { AutoSize = true, WrapContents = true };
    readonly NumericUpDown speed = new() { Minimum=0, Maximum=1000, Value=200, Increment=10, Width=68 };
    readonly NumericUpDown speedY = new() { Minimum=0, Maximum=1000, Value=200, Increment=10, Width=68 };
    readonly FlowLayoutPanel verticalSpeed = new() { Width=125, Height=30, WrapContents=false, Margin=new Padding(0) };
    readonly Label speedResult = Caption("");
    readonly FlowLayoutPanel reverseControls = new() { AutoSize=true, WrapContents=true };
    readonly NumericUpDown reverseRatio = new() { Minimum=0, Maximum=150, Value=90, Width=62 };
    readonly Label reverseResult = Caption("");
    readonly FlowLayoutPanel sourceControls = new() { AutoSize=true, WrapContents=true };
    readonly ComboBox source = new() { Width=134, DropDownStyle=ComboBoxStyle.DropDownList };
    readonly ComboBox voiceMode = new() { Width=143, DropDownStyle=ComboBoxStyle.DropDownList };
    readonly CheckBox handDirections = new() { Text="上下左右", Checked=true, AutoSize=true, Margin=new Padding(6,7,4,0) };
    readonly Label sourceStatus = Caption("");
    byte? lastSource;
    bool sourcePending;
    int lastVoiceMode=-1;
    bool voiceModePending;
    bool? lastHandDirections;
    byte? lastRatio;
    byte? lastGestureMask;
    readonly FlowLayoutPanel gestureControls = new() { AutoSize=true, WrapContents=true };
    readonly CheckBox[] gestureOptions = new[] {"顺时针", "逆时针", "单击", "双击"}
        .Select(name=>new CheckBox { Text=name, AutoSize=true, Margin=new Padding(6,7,4,0) }).ToArray();
    (ushort X, ushort? Y)? lastSpeedSetting;
    readonly NumericUpDown cx = Coordinate(1,8,4.5m);
    readonly NumericUpDown cy = Coordinate(.7m,4.3m,2.5m);
    readonly NumericUpDown sx = Coordinate(.8m,9,4.5m);
    readonly NumericUpDown sy = Coordinate(.6m,5,2.5m);
    (ushort X, ushort Y, ushort SpanX, ushort SpanY)? lastMap;
    readonly HashSet<Keys> pressed = new();
    int downs, ups;

    public DirectionPadPanel(Func<string, Task<string>> send, Action<string> log, ComboBox orientation)
    {
        Dock = DockStyle.Fill;
        AutoScroll = true;
        FlowDirection = FlowDirection.TopDown;
        WrapContents = false;
        Padding = new Padding(4);
        source.Items.AddRange(["手势","语音","手势和语音"]);
        source.SelectedIndex=0;
        source.SelectionChangeCommitted += async (_,_) => {
            int selected=source.SelectedIndex+1;
            sourcePending=true;
            SyncSourceControl();
            try { await SendCommand($"pad source {selected}"); }
            finally { sourcePending=false; SyncSourceControl(); }
        };
        voiceMode.Items.AddRange(["快速","均衡","灵敏","严格（防误触）"]);
        voiceMode.SelectionChangeCommitted += async (_,_) => {
            int selected=voiceMode.SelectedIndex;
            voiceModePending=true;
            SyncVoiceModeControl();
            try {
                string response=await SendCommand($"voice mode {selected}");
                if (VoiceResult.ParseModeReply(response) is int confirmed) lastVoiceMode=confirmed;
            } finally { voiceModePending=false; SyncVoiceModeControl(); }
        };
        sourceControls.Controls.AddRange([Caption("方向键来源"),source,Caption("方向旋转"),orientation,Button("启用方向键","pad on"),
            Button("松键并停用","pad off"),sourceStatus,Caption("语音模式"),voiceMode]);
        controls.Controls.AddRange([
            Button("动态识别", "mode dynamic"), Button("空场校准", "forcecal"), Button("链路状态", "pad status"),
            Button("测 ↑", "pad test up"), Button("测 ↓", "pad test down"),
            Button("测 ←", "pad test left"), Button("测 →", "pad test right")
        ]);
        var keyboard = new FlowLayoutPanel { AutoSize = true };
        keyboard.Controls.AddRange([capture, host]);
        var apply = new Button { Text = "应用分区", AutoSize = true };
        apply.Click += async (_, _) => await SendCommand($"pad map {(int)(cx.Value*1000)} {(int)(cy.Value*1000)} {(int)(sx.Value*1000)} {(int)(sy.Value*1000)}");
        mapControls.Controls.AddRange([Caption("中心 X / Y"), cx, cy, Caption("横 / 纵跨度"), sx, sy, apply,
            Button("恢复分区", "pad map 4500 2500 4500 2500")]);
        var applySpeed = new Button { Text = "应用速度门槛", AutoSize = true };
        applySpeed.Click += async (_, _) => await SendCommand(lastSpeedSetting?.Y!=null
            ? $"pad speed {(int)speed.Value} {(int)speedY.Value}" : $"pad speed {(int)speed.Value}");
        verticalSpeed.Controls.AddRange([Caption("上下"),speedY]);
        speedControls.Controls.AddRange([Caption("最低挥速（%视场/秒）  左右"), speed, verticalSpeed, applySpeed, speedResult]);
        var applyRatio = new Button { Text="应用反向比例", AutoSize=true };
        applyRatio.Click += async (_, _) => await SendCommand($"pad reverse {(int)reverseRatio.Value}");
        reverseControls.Controls.AddRange([Caption("反向峰值速度比 (%)"),reverseRatio,applyRatio,reverseResult]);
        var applyGestures = new Button {Text="应用识别开关", AutoSize=true};
        applyGestures.Click += async (_,_) => {
            int mask=0;
            for (int i=0;i<gestureOptions.Length;i++) {
                if (gestureOptions[i].Checked) mask|=1<<i;
            }
            await SendCommand(lastHandDirections.HasValue
                ? $"pad gestures {mask} {(handDirections.Checked?1:0)}"
                : $"pad gestures {mask}");
        };
        gestureControls.Controls.AddRange([Caption("手势识别"),handDirections]);
        gestureControls.Controls.AddRange(gestureOptions);
        gestureControls.Controls.Add(applyGestures);
        Controls.AddRange([sourceControls, gestureControls, speedControls, reverseControls, optical, radio,
            controls, mapControls, keyboard]);
        SetStatus(null);
        capture.PreviewKeyDown += (_, e) => { if (IsArrow(e.KeyCode)) e.IsInputKey = true; };
        capture.KeyDown += (_, e) => {
            if (!IsArrow(e.KeyCode)) return;
            e.Handled = true;
            if (pressed.Add(e.KeyCode)) { ++downs; Report(e.KeyCode, "按下"); }
        };
        capture.KeyUp += (_, e) => {
            if (!IsArrow(e.KeyCode)) return;
            e.Handled = true;
            if (pressed.Remove(e.KeyCode)) { ++ups; Report(e.KeyCode, "松开"); }
        };
        capture.Leave += (_, _) => pressed.Clear();

        Button Button(string title, string command)
        {
            var button = new Button { Text = title, AutoSize = true };
            button.Click += async (_, _) => {
                if (command == "pad on" || command.StartsWith("pad test ")) capture.Focus();
                await SendCommand(command);
            };
            return button;
        }

        async Task<string> SendCommand(string command)
        {
            try { return await send(command); }
            catch (Exception ex) { log(ex.Message); return ""; }
        }

        void Report(Keys key, string action)
        {
            host.Text = $"Windows {action} {key}   按下 {downs} / 松开 {ups}";
            log(host.Text);
        }
    }

    static bool IsArrow(Keys key) => key is Keys.Up or Keys.Down or Keys.Left or Keys.Right;
    static Label Caption(string value) => new() { Text=value, AutoSize=true, Margin=new Padding(5,6,2,0) };
    static NumericUpDown Coordinate(decimal min, decimal max, decimal value) => new() {
        Width=66, Minimum=min, Maximum=max, Value=value, Increment=.05m, DecimalPlaces=2
    };

    void SyncSourceControl()
    {
        source.Enabled=lastSource.HasValue && !sourcePending;
        if (!sourcePending && !source.DroppedDown && lastSource is byte actual && source.SelectedIndex!=actual-1)
            source.SelectedIndex=actual-1;
    }

    void SyncVoiceModeControl()
    {
        voiceMode.Enabled=lastVoiceMode>=0 && !voiceModePending;
        if (!voiceModePending && !voiceMode.DroppedDown && voiceMode.SelectedIndex!=lastVoiceMode)
            voiceMode.SelectedIndex=lastVoiceMode;
    }

    public void SetStatus(PadStatus? pad, bool demo = false, int appliedVoiceMode = -1)
    {
        controls.Enabled = pad != null && !demo;
        sourceControls.Enabled = controls.Enabled;
        lastSource=pad?.DirectionSource;
        SyncSourceControl();
        lastVoiceMode=appliedVoiceMode;
        SyncVoiceModeControl();
        handDirections.Visible = pad?.HandDirections!=null;
        mapControls.Enabled = controls.Enabled;
        mapControls.Visible = pad is { MotionMode:false };
        speedControls.Enabled = controls.Enabled;
        speedControls.Visible = pad is { MotionMode:true, MinimumSpeed:not null };
        verticalSpeed.Visible = pad?.MinimumSpeedY!=null;
        reverseControls.Enabled = controls.Enabled;
        reverseControls.Visible = pad is { MotionMode:true, ReverseRatio:not null };
        gestureControls.Enabled = controls.Enabled;
        gestureControls.Visible = pad is { MotionMode:true, ExtraGestures:not null };
        if (pad == null)
        {
            optical.Text = "等待方向键固件状态（P2.7 TX / P2.6 RX）";
            radio.Text = "";
            lastMap=null;
            lastSpeedSetting=null;
            lastRatio=null;
            lastGestureMask=null;
            lastHandDirections=null;
            sourceStatus.Text="";
            return;
        }

        var map=(pad.CenterX,pad.CenterY,pad.SpanX,pad.SpanY);
        if (lastMap!=map)
        {
            cx.Value=pad.CenterX/1000m; cy.Value=pad.CenterY/1000m;
            sx.Value=pad.SpanX/1000m; sy.Value=pad.SpanY/1000m;
            lastMap=map;
        }

        if (pad.HandDirections is bool enabled && lastHandDirections!=enabled)
        {
            lastHandDirections=enabled;
            handDirections.Checked=enabled;
        }
        string output = demo ? "离线演示" : pad.Enabled ? "方向键输出已启用" : "方向键输出已停用";
        sourceStatus.Text=output;
        if (pad.MotionMode)
        {
            if (pad.ExtraGestures is byte mask && lastGestureMask!=mask)
            {
                lastGestureMask=mask;
                for (int i=0;i<gestureOptions.Length;i++) gestureOptions[i].Checked=(mask & (1<<i))!=0;
            }
            if (pad.MinimumSpeed is ushort minimum && lastSpeedSetting!=(minimum,pad.MinimumSpeedY))
            {
                lastSpeedSetting=(minimum,pad.MinimumSpeedY);
                speed.Value=minimum;
                if(pad.MinimumSpeedY is ushort minimumY) speedY.Value=minimumY;
            }
            if (pad.ReverseRatio is byte ratio && lastRatio!=ratio)
            {
                lastRatio=ratio;
                reverseRatio.Value=ratio;
            }
            reverseResult.Text=pad.ReverseRatio is byte currentRatio
                ? $"板端 {currentRatio}%  ·  0 关闭  ·  回程过滤 {pad.ReturnSwipes} 次" : "";
            string result=pad.ReturnRejected ? "回程过滤" : pad.LastSwipeRejected ? "速度不足" : "通过";
            string lastSwipe = pad.LastSwipe==0 ? "上次挥动：—" :
                $"{SensorFrame.Names[pad.LastSwipe]} {pad.LastSpeed}%/秒 · {result}";
            speedResult.Text = $"{lastSwipe}   慢挥过滤 {pad.SlowSwipes} 次";
            string state = pad.AlgorithmState switch { 1 => "动作追踪中", 2 => "旋转追踪中", _ => "等待动作" };
            string last = pad.LastMotion==0 ? "—" : SensorFrame.Names[pad.LastMotion];
            optical.Text = $"{output}   {state}   最近动作：{last}   已识别 {pad.MotionCount} 次";
        }
        else
        {
            PointF? view=pad.Position is PointF point?SensorGrid.ToView(point,pad.ViewQuarterTurns):null;
            string position = view is PointF target ? $"X {target.X:F2} / Y {target.Y:F2}   峰值 {pad.Peak}" : "无有效目标";
            optical.Text = $"{output}   {position}   候选 {PadStatus.Direction(pad.Candidate)} {pad.StableFrames}/3   判定 {PadStatus.Direction(pad.Active)}";
        }
        string link = !pad.UartReady ? "UART2 初始化失败" : !pad.AckFresh ? "等待 CH582 回包" :
            $"{pad.Mode}　ACK {pad.AckCount}　{(pad.RadioReady ? "无线就绪" : "等待无线连接")}";
        radio.Text = demo ? "演示状态。按键计数只记录本窗口焦点下收到的 Windows 输入。" :
            $"{(pad.Testing ? "测试输出" : "HID 请求")} {PadStatus.Key(pad.Usage)}　{link}　" +
            (pad.Applied ? "CH582 已提交 HID" : "等待该状态的 HID 确认");
    }
}
