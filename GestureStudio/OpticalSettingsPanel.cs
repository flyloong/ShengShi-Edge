namespace GestureStudio;

internal sealed class OpticalSettingsPanel : FlowLayoutPanel
{
    readonly FlowLayoutPanel settings = new() { AutoSize=true, WrapContents=false };
    readonly ComboBox integration = new() { Width=142, DropDownStyle=ComboBoxStyle.DropDownList };
    readonly NumericUpDown start = new() { Minimum=52, Maximum=4095, Value=400, Increment=10, Width=72 };
    readonly NumericUpDown hold = new() { Minimum=51, Maximum=4094, Value=300, Increment=10, Width=72 };
    readonly Label current = new() { AutoSize=true, Margin=new Padding(6,10,3,4) };
    readonly Label note = new() { AutoSize=true, Margin=new Padding(6,6,3,4) };
    readonly Label reply = new() { AutoSize=true, Margin=new Padding(6,6,3,4) };
    OpticalSettings? previous;
    bool sending;

    public OpticalSettingsPanel(Func<string,Task<string>> send)
    {
        Dock=DockStyle.Fill;
        AutoScroll=true;
        FlowDirection=FlowDirection.TopDown;
        WrapContents=false;
        Padding=new Padding(5);
        integration.Items.AddRange(["25 µs（标准）","50 µs（弱回波）"]);
        integration.SelectedIndex=0;
        settings.Controls.AddRange([Caption("积分时间"),integration,Caption("开始追踪"),start,
            Caption("保持追踪"),hold,Button("应用设置",Apply),Button("恢复默认",Restore),
            Button("重新空场校准",()=>send("forcecal"))]);
        note.Text="切换积分前请移开手。50 µs 会拉长每帧采样时间。降低追踪门槛时，观察空场是否出现误追踪。";
        Controls.AddRange([settings,current,note,reply]);
        SetStatus(null);

        Task<string> Apply()
        {
            if (hold.Value>=start.Value) return Task.FromResult("保持追踪门槛须低于开始追踪门槛。");
            return send($"range set {(integration.SelectedIndex==1?50:25)} {(int)start.Value} {(int)hold.Value}");
        }
        async Task<string> Restore()
        {
            string response=await send("range set 25 400 300");
            if (response=="OK range 25 400 300") ShowValues(25,400,300);
            return response;
        }

        Button Button(string title, Func<Task<string>> action)
        {
            var button=new Button { Text=title, AutoSize=true };
            button.Click+=async (_,_)=> {
                sending=true;
                settings.Enabled=false;
                try { reply.Text=await action(); }
                catch(Exception ex) { reply.Text=ex.Message; }
                finally { sending=false; settings.Enabled=previous!=null; }
            };
            return button;
        }
    }

    static Label Caption(string text) => new() { Text=text, AutoSize=true, Margin=new Padding(5,8,3,0) };

    void ShowValues(ushort integrationUs, ushort startThreshold, ushort holdThreshold)
    {
        integration.SelectedIndex=integrationUs==50?1:0;
        start.Value=startThreshold;
        hold.Value=holdThreshold;
    }

    public void SetStatus(PadStatus? pad, bool demo=false)
    {
        var optics=pad?.Optics;
        settings.Enabled=!sending && !demo && optics!=null;
        if (optics!=previous) {
            previous=optics;
            if (optics!=null) {
                ShowValues(optics.Integration,optics.Start,optics.Hold);
            } else if (!sending) {
                reply.Text="";
            }
        }

        current.Text=optics==null ? "连接支持距离设置的 MAX78000 固件后可调。" :
            $"{(demo?"演示":"板端")}  {optics.Integration} µs    开始 {optics.Start} / 保持 {optics.Hold}" +
            $"    帧间隔约 {optics.PeriodUs/1000f:F2} ms    峰值 {pad!.Peak}" +
            (pad.Tracking ? "    追踪中" : "    等待追踪");
    }
}
