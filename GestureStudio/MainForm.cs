using System.IO.Ports;
using System.Drawing.Imaging;
using System.Diagnostics;
using System.Speech.Synthesis;
using System.Media;
using System.Threading.Channels;
namespace GestureStudio;

public sealed class MainForm : Form
{
    CameraForm? cameraView;
    TabControl? navigation;
    readonly DirectionPadPanel padPanel;
    readonly OpticalSettingsPanel opticalPanel;
    readonly TabPage padPage=new("方向控制");
    readonly TabPage opticalPage=new("采样与距离");
    const string WindowTitle="Gesture Studio · MAX25405 / MAX78000";
    PadStatus? demoPad;
    public void PreviewRange(string path) {
        navigation!.SelectedTab=opticalPage;
        timer.Stop();
        ShowDemoFrame();
        demoPad=demoPad! with { Optics=new OpticalSettings(50,320,240,19600) };
        UpdatePad();
        Application.DoEvents();
        using var bitmap=new Bitmap(Width,Height); DrawToBitmap(bitmap,new Rectangle(0,0,Width,Height)); bitmap.Save(path);
    }
    public void PreviewPad(string path) {
        navigation!.SelectedTab=padPage;
        timer.Stop();
        ShowDemoFrame(new PointF(7.6f,2.5f),1);
        demoPad=demoPad! with { Flags=1, MotionMode=true, LastMotion=4, MotionCount=1, MotionSequence=demoSeq,
            MinimumSpeed=200, MinimumSpeedY=200, Orientation=1, LastSpeed=280, LastSwipe=4,
            ReverseRatio=90, ExtraGestures=0, PixelStride=1, DebugBaud=921600, HandDirections=true,
            DirectionSource=3, VoiceState=1 };
        demoVoice=new VoiceResult(1,0,0,9680,0,1800,2,DateTime.UtcNow,true);
        UpdatePad();
        Application.DoEvents();
        using var bitmap=new Bitmap(Width,Height); DrawToBitmap(bitmap,new Rectangle(0,0,Width,Height)); bitmap.Save(path);
    }
    readonly RecognitionReadout voiceInfo=new("最近语音",Color.FromArgb(56,79,110));
    readonly RecognitionReadout gesture=new("最近手势",Color.FromArgb(22,155,140));
    (uint Count,uint Sequence,byte Gesture)? lastMotion;
    SensorFrame? lastGestureFrame;
    DateTimeOffset? lastMotionTime;
    VoiceResult? demoVoice;
    void OpenCamera(){if(cameraView==null || cameraView.IsDisposed)cameraView=new CameraForm(Send);cameraView.Show(this);cameraView.BringToFront();}
    readonly Heatmap heatmap=new();
    readonly ImageProcessing processing=new();
    AdvancedForm? advanced; SpeechSynthesizer? speaker; bool speak,beep;
    DateTime feedbackAt=DateTime.MinValue;
    List<RecordedFrame>? playback; int playbackIndex; double playbackTime; DateTime playbackTick; bool playing;
    readonly Button playbackPause=new() { Text="回放暂停",AutoSize=true };
    readonly Label playbackPosition=new() { AutoSize=true,Padding=new Padding(4) };
    void ResetDisplayHistory() { heatmap.Trail.Clear();heatmap.ClearMotionTrail();heatmap.Centroid=null;heatmap.Invalidate(); }
    void OpenAdvanced() {
        if(advanced==null || advanced.IsDisposed) advanced=new AdvancedForm(heatmap,processing,Send,(s,b)=> { speak=s;beep=b; },ResetDisplayHistory);
        advanced.Show(this);advanced.BringToFront();
    }
    public void PreviewAdvanced(string path) { OpenAdvanced();Application.DoEvents();using var bitmap=new Bitmap(advanced!.Width,advanced.Height);advanced.DrawToBitmap(bitmap,new Rectangle(0,0,advanced.Width,advanced.Height));bitmap.Save(path); }
    void OpenPlayback() {
        if(device!=null) { Log("请断开设备后再回放");return; }
        using var dialog=new OpenFileDialog { Filter="Gesture Studio 原始 CSV|*.csv" };if(dialog.ShowDialog()!=DialogResult.OK) return;
        try { var loaded=Playback.Load(dialog.FileName);demo=false;heatmap.Demo=false;demoButton.Text="离线演示";playback=loaded;RestartPlayback();Log("回放文件："+dialog.FileName+"；旧 CSV 未保存 LED/N/区域信息，回放中这些字段不可用。"); } catch(Exception ex) { Log("回放失败："+ex.Message); }
    }
    void RestartPlayback() { if(playback==null)return;playbackIndex=0;playbackTime=0;playbackTick=DateTime.UtcNow;playing=true;ClearFrame(); }

    readonly ComboBox baud=new(){Width=100,DropDownStyle=ComboBoxStyle.DropDownList};
    readonly ComboBox orientationBox=new(){Width=95,DropDownStyle=ComboBoxStyle.DropDownList};
    int displayOrientation;
    bool orientationPending;
    readonly ComboBox ports=new() { Width=105,DropDownStyle=ComboBoxStyle.DropDownList };
    readonly Label connection=new() { AutoSize=true,Text="未连接",Padding=new Padding(8) };
    readonly Label receiveRate=RateValue("接收帧率");
    readonly Label refreshRate=RateValue("刷新帧率");
    readonly FrameReadout metrics=new();
    readonly TextBox log=new() { Multiline=true,ReadOnly=true,ScrollBars=ScrollBars.Vertical,Dock=DockStyle.Fill,Font=new Font("Consolas",10),BackColor=Color.FromArgb(245,247,251) };
    readonly Button connect=new() { Text="连接设备",AutoSize=true };
    readonly Button pause=new() { Text="暂停采集",AutoSize=true };
    readonly Button demoButton=new() { Text="离线演示",AutoSize=true };
    readonly Button recordButton=new() { Text="开始 CSV 录制",AutoSize=true };
    readonly System.Windows.Forms.Timer timer=new() { Interval=50 };
    SensorConnection? device; bool demo,recording,closing;
    uint demoSeq; long lastCount,paintedFrames,lastPaintCount;
    long fpsAt=Stopwatch.GetTimestamp();
    SensorFrame? current;
    SensorFrame? lastPainted;
    static FlowLayoutPanel Row() => new() { AutoSize=true,Dock=DockStyle.Top,Padding=new Padding(2),Margin=new Padding(0),WrapContents=true };
    static Label L(string text) => new() { Text=text,AutoSize=true,Margin=new Padding(5,8,4,4) };
    static Label RateValue(string name) => new() {
        AccessibleName=name, Text="—", Width=52, Height=34, Margin=new Padding(0),
        TextAlign=ContentAlignment.MiddleRight, ForeColor=Color.FromArgb(25,43,65)
    };
    static Label RateLabel(string name) => new() {
        Text=name, Width=94, Height=34, Margin=new Padding(0),
        TextAlign=ContentAlignment.MiddleLeft, ForeColor=Color.FromArgb(79,97,117)
    };
    static NumericUpDown Number(int min,int max,int value,int width=65) => new() { Minimum=min,Maximum=max,Value=value,Width=width };
    Button ActionButton(string text,Action action) { var b=new Button { Text=text,AutoSize=true,Margin=new Padding(4) }; b.Click+=(_,_)=>action(); return b; }
    void Log(string s) { if(log.TextLength>30000) log.Text=log.Text[^15000..]; log.AppendText(s+Environment.NewLine); }
    async Task Send(string command) { try { if(device==null) throw new IOException("请先连接设备"); await device.Command(command); } catch(Exception ex) { Log(ex.Message); } }
    Task<string> SendOptical(string command) => device?.Command(command) ??
        Task.FromException<string>(new IOException("请先连接设备"));
    public MainForm(bool connectOnOpen=false,bool rangeOnOpen=false) {
        padPanel=new DirectionPadPanel(SendOptical,Log,orientationBox);
        opticalPanel=new OpticalSettingsPanel(SendOptical);
        Text=WindowTitle; ClientSize=new Size(1220,860); MinimumSize=new Size(1080,760);
        Font=new Font("Microsoft YaHei UI",10); BackColor=Color.White; StartPosition=FormStartPosition.CenterScreen;
        var root=new TableLayoutPanel { Dock=DockStyle.Fill,ColumnCount=1,RowCount=3,Padding=new Padding(14) };
        root.RowStyles.Add(new(SizeType.Absolute,58)); root.RowStyles.Add(new(SizeType.Absolute,54)); root.RowStyles.Add(new(SizeType.Percent,100)); Controls.Add(root);
        var header=new Panel { Dock=DockStyle.Fill };
        var rates=new FlowLayoutPanel { Dock=DockStyle.Right,Width=304,WrapContents=false,Padding=new Padding(0,9,0,0) };
        rates.Controls.AddRange([RateLabel("接收 FPS"),receiveRate,RateLabel("刷新 FPS"),refreshRate]);
        receiveRate.Margin=new Padding(0,0,12,0);
        header.Controls.Add(new Label { Text="GESTURE STUDIO    /    语音与手势控制",Dock=DockStyle.Fill,Font=new Font("Microsoft YaHei UI",21,FontStyle.Bold),ForeColor=Color.FromArgb(25,43,65),TextAlign=ContentAlignment.MiddleLeft });
        header.Controls.Add(rates);
        root.Controls.Add(header,0,0);
        baud.Items.AddRange(["115200","230400","460800","921600"]);baud.SelectedItem="921600";
        var toolbar=Row(); root.Controls.Add(toolbar,0,1); toolbar.Controls.AddRange([L("串口"),ports,ActionButton("刷新",Scan),connect,baud,pause,demoButton,connection]);
        connect.Click+=async (_,_)=>await ToggleConnection(); pause.Click+=async (_,_)=> { if(device!=null) await Send(device.Streaming?"!pause":"!resume"); };
        demoButton.Click+=(_,_)=> { if(device!=null) { Log("请先断开设备，再开启离线演示"); return; } playback=null; demo=!demo; processing.Reset();ResetDisplayHistory(); heatmap.Demo=demo; demoButton.Text=demo?"结束演示":"离线演示"; if(!demo) ClearFrame(); };
        var split=new SplitContainer {
            Name="workspaceSplit", Size=new Size(1192,720), Dock=DockStyle.Fill,
            Orientation=Orientation.Horizontal, FixedPanel=FixedPanel.Panel2,
            SplitterWidth=9, Panel1MinSize=238, Panel2MinSize=132, SplitterDistance=393,
            BackColor=Color.FromArgb(218,226,235)
        };
        split.Panel1.BackColor=split.Panel2.BackColor=Color.White;
        split.Paint+=(_,e)=> {
            var grip=split.SplitterRectangle;
            using var brush=new SolidBrush(Color.FromArgb(108,128,149));
            e.Graphics.FillRectangle(brush,grip.Left+(grip.Width-42)/2,grip.Top+(grip.Height-3)/2,42,3);
        };
        root.Controls.Add(split,0,2);
        var body=new TableLayoutPanel { Dock=DockStyle.Fill,ColumnCount=2,RowCount=1 }; body.ColumnStyles.Add(new(SizeType.Percent,100)); body.ColumnStyles.Add(new(SizeType.Absolute,355)); split.Panel1.Controls.Add(body);
        var imagePanel=new TableLayoutPanel { Dock=DockStyle.Fill,RowCount=2,ColumnCount=1 }; imagePanel.RowStyles.Add(new(SizeType.Absolute,48)); imagePanel.RowStyles.Add(new(SizeType.Percent,100)); body.Controls.Add(imagePanel,0,0);
        var scale=Row(); var auto=new CheckBox { Text="自动色阶",Checked=true,AutoSize=true }; var nums=new CheckBox { Text="像素数值",Checked=true,AutoSize=true }; var low=Number(-32768,32766,0,75); var high=Number(-32767,32767,4000,75);
        auto.CheckedChanged+=(_,_)=> { heatmap.AutoRange=auto.Checked; heatmap.Invalidate(); }; nums.CheckedChanged+=(_,_)=> { heatmap.Numbers=nums.Checked; heatmap.Invalidate(); };
        heatmap.Paint+=(_,_)=> {
            if (heatmap.Frame is SensorFrame frame && !ReferenceEquals(frame,lastPainted)) {
                lastPainted=frame;
                ++paintedFrames;
            }
        };
        low.ValueChanged+=(_,_)=> { if(low.Value>=high.Value) high.Value=low.Value+1; heatmap.ScaleMin=(int)low.Value; heatmap.Invalidate(); }; high.ValueChanged+=(_,_)=> { if(high.Value<=low.Value) low.Value=high.Value-1; heatmap.ScaleMax=(int)high.Value; heatmap.Invalidate(); };
        scale.Controls.AddRange([auto,nums,L("下限"),low,L("上限"),high]); imagePanel.Controls.Add(scale,0,0); imagePanel.Controls.Add(heatmap,0,1);
        var side=new Panel { Dock=DockStyle.Fill,AutoScroll=true,Padding=new Padding(5) }; body.Controls.Add(side,1,0);
        var stack=new FlowLayoutPanel { Dock=DockStyle.Top,AutoSize=true,FlowDirection=FlowDirection.TopDown,WrapContents=false,Width=345 }; side.Controls.Add(stack);
        stack.Controls.AddRange([gesture,voiceInfo,metrics]);
        var mode=new ComboBox { Width=145,DropDownStyle=ComboBoxStyle.DropDownList }; mode.Items.AddRange(["动态手势","位置追踪","停留点击"]); mode.SelectedIndex=0;
        var modeRow=Row(); modeRow.Controls.AddRange([mode,ActionButton("应用模式",()=>_=Send("mode "+new[]{"dynamic","tracking","linger"}[mode.SelectedIndex]))]); stack.Controls.Add(modeRow);
        var cols=Number(1,10,3); var rows=Number(1,6,2); var region=Row(); region.Controls.AddRange([L("区域"),cols,L("×"),rows,ActionButton("设置",()=>_=Send($"regions {cols.Value} {rows.Value}"))]); stack.Controls.Add(region);
        var gear=Number(0,100,10); var gearRow=Row(); gearRow.Controls.AddRange([L("比例"),gear,ActionButton("设置",()=>_=Send($"gear {gear.Value}")),ActionButton("校准",()=>_=Send("forcecal"))]); stack.Controls.Add(gearRow);
        orientationBox.Items.AddRange(["0°","90°","180°","270°"]); orientationBox.SelectedIndex=0;
        orientationBox.SelectionChangeCommitted+=async (_,_)=>await SendOrientation(orientationBox.SelectedIndex);
        var commands=Row(); commands.Controls.AddRange([ActionButton("摄像头",OpenCamera),ActionButton("读取状态",()=>_=Send("status")),ActionButton("重设传感器",()=>_=Send("reset"))]); stack.Controls.Add(commands);
        var files=Row(); files.Controls.AddRange([ActionButton("保存 PNG",SaveImage),recordButton]); recordButton.Click+=(_,_)=>ToggleRecord(); stack.Controls.Add(files);
        var tabs=navigation=new TabControl { Dock=DockStyle.Fill };
        var extra=new TabPage("高级功能 / 回放");var extraRow=Row();extra.Controls.Add(extraRow);
        extraRow.Controls.AddRange([ActionButton("图像处理 / 手势开关 / 反馈",OpenAdvanced),ActionButton("打开 CSV 回放",OpenPlayback),playbackPause,ActionButton("从头播放",RestartPlayback),ActionButton("退出回放",()=> { playback=null;playing=false;ClearFrame(); }),playbackPosition]);
        playbackPause.Click+=(_,_)=> { playing=!playing;playbackTick=DateTime.UtcNow; };
        split.Panel2.Controls.Add(tabs);
        var logPage=new TabPage("事件 / 状态日志"); logPage.Controls.Add(log);
        padPage.Controls.Add(padPanel);
        opticalPage.Controls.Add(opticalPanel);
        tabs.TabPages.AddRange([padPage,opticalPage,logPage,extra]);
        tabs.SelectedTab=rangeOnOpen?opticalPage:padPage;
        var regPage=new TabPage("寄存器 / 诊断"); tabs.TabPages.Add(regPage); var reg=Row(); regPage.Controls.Add(reg);
        var address=Number(0,255,1); address.Hexadecimal=true; var length=Number(1,120,6); var led=Number(0,15,15);
        reg.Controls.AddRange([L("地址 (HEX)"),address,L("字节数"),length,ActionButton("读取寄存器",()=> { if(address.Value+length.Value>256) { Log("读取范围超出 0xFF"); return; } _=Send($"reg read 0x{(int)address.Value:X2} {length.Value}"); }),L("LED 占空比"),led,ActionButton("写入 0x06",async ()=> { await Send($"reg write 6 {led.Value}"); await Send("reg read 6 1"); }),ActionButton("语音状态",()=>_=Send("voice status")),ActionButton("语音模型自检",()=>_=Send("voice test")),ActionButton("版本",()=>_=Send("ver")),ActionButton("Ping",()=>_=Send("ping"))]);
        var note=new Label { Dock=DockStyle.Bottom,Height=70,Text="寄存器读取结果显示在日志页。写入仅开放固件允许的 LED 寄存器 0x06。\r\n新版协议支持命令、手势和摄像头分包交错传输。图中像素是红外反射强度，不是摄像头照片。\r\n请勿同时使用网页监视器或串口助手占用同一端口。",Padding=new Padding(10) }; regPage.Controls.Add(note);
        timer.Tick+=(_,_)=>UpdateFrame(); timer.Start(); Scan();
        if (connectOnOpen) Shown+=async (_,_)=>await ToggleConnection();
        FormClosing+=async (_,e)=> { if(closing) return; e.Cancel=true; closing=true; timer.Stop(); speaker?.Dispose(); if(device!=null) await device.StopAsync(); Close(); };
        Log("就绪。选择 P2.6/P2.7 对应的串口后连接（本机 COM6）；无硬件时可用“离线演示”。");
    }
    void Scan() { string previous=ports.Text; ports.Items.Clear(); ports.Items.AddRange(SerialPort.GetPortNames().Order().ToArray()); if(ports.Items.Contains(previous)) ports.SelectedItem=previous; else if(ports.Items.Contains("COM6")) ports.SelectedItem="COM6"; else if(ports.Items.Contains("COM3")) ports.SelectedItem="COM3"; else if(ports.Items.Count>0) ports.SelectedIndex=0; }
    async Task ToggleConnection() {
        connect.Enabled=false;
        try {
            if(device!=null) { await device.StopAsync(); while(device.Messages.TryDequeue(out var m)) Log(m); device=null; recording=false; recordButton.Text="开始 CSV 录制"; connect.Text="连接设备"; ClearFrame(); }
            else {
                if(ports.SelectedItem==null) { Log("没有可用串口"); return; }
                demo=false; playback=null; heatmap.Demo=false; demoButton.Text="离线演示";
                ClearFrame(); lastCount=0; lastPaintCount=paintedFrames; fpsAt=Stopwatch.GetTimestamp();
                var connection=new SensorConnection();
                int speed=int.Parse(baud.Text);
                WatchFrames(connection);
                device=connection;
                connection.Start(ports.Text,speed);
                connect.Text="断开设备";
            }
        } finally { connect.Enabled=true; }
    }
    void ClearFrame() {
        processing.Reset();ResetDisplayHistory(); current=null; heatmap.Frame=null; heatmap.Invalidate();
        lastMotion=null; lastMotionTime=null; lastGestureFrame=null; demoVoice=null;
        metrics.Clear(); gesture.UpdateResult(); voiceInfo.UpdateResult();
        receiveRate.Text=refreshRate.Text="—"; Text=WindowTitle;
    }
    public void ShowDemoFrame(PointF? fixedPosition=null,byte turns=0) {
        demo=true; heatmap.Demo=true; demoButton.Text="结束演示"; demoSeq+=2;
        float x=fixedPosition?.X??4.5f+2.8f*(float)Math.Sin(demoSeq/40f);
        float y=fixedPosition?.Y??2.5f+1.5f*(float)Math.Cos(demoSeq/55f);
        short[] pixels=Enumerable.Range(0,60).Select(i=>(short)(80+2700*Math.Exp(-((i%10-x)*(i%10-x)+(i/10-y)*(i/10-y))/3))).ToArray();
        current=new SensorFrame(0,1,pixels.Max(),15,x,y,0,0,0,-1,-1,0,demoSeq,pixels) { QuarterTurns=turns };
        Present(current); connection.Text="离线演示 · 非硬件数据";
        demoPad=new PadStatus(2,0,0,0,0,0,0,demoSeq,(short)(x*1000),(short)(y*1000),pixels.Max(),0,0,DateTime.UtcNow);
    }
    void ApplyOrientation(int value) {
        if (displayOrientation==value) return;
        displayOrientation=value;
        processing.Reset(); ResetDisplayHistory();
    }
    void SyncOrientationControl() {
        orientationBox.Enabled=!orientationPending && device?.Connected==true;
        if (!orientationPending && !orientationBox.DroppedDown && orientationBox.SelectedIndex!=displayOrientation)
            orientationBox.SelectedIndex=displayOrientation;
    }
    async Task SendOrientation(int value) {
        orientationPending=true;
        SyncOrientationControl();
        try {
            var source=device??throw new IOException("请先连接设备");
            string command=(value&1)!=0?$"orient {value*90}":$"flip {value/2}";
            string response=await source.Command(command);
            if (response!="flip=0" && response!=$"OK orient {value*90}") throw new IOException(response);
            if (device==source && Volatile.Read(ref source.Pad)?.Orientation==null) ApplyOrientation(value);
        } catch(Exception ex) { Log(ex.Message); }
        finally { orientationPending=false; SyncOrientationControl(); }
    }
    void UpdatePad() {
        var pad=demo?demoPad:device?.Connected==true?Volatile.Read(ref device.Pad):null;
        if (!demo && pad!=null && DateTime.UtcNow-pad.Received>TimeSpan.FromMilliseconds(500)) pad=null;
        if (pad?.Orientation is byte turns) ApplyOrientation(turns);
        SyncOrientationControl();
        padPanel.SetStatus(pad,demo,demo?1:device?.Connected==true?device.VoiceMode:-1);
        opticalPanel.SetStatus(pad,demo);
        heatmap.SetPadOverlay(navigation?.SelectedTab==padPage ? pad : null);
        if (pad is { MotionMode:true }) UpdateMotionReadout(pad);
        else lastMotion=null;
        var voice=demo?demoVoice:device?.Connected==true?Volatile.Read(ref device.Voice):null;
        string voiceStatus=pad?.VoiceState switch {
            5 => "识别故障",
            6 => "准备中",
            3 => "模型自检中",
            4 => "未开启",
            1 => voice is {IsTest:false}?$"{voice.Confidence/100.0:F0}%":"等待口令",
            _ => ""
        };
        if (voice is { IsTest:false }) voiceInfo.UpdateResult(voice.Name,voice.Received,voiceStatus);
        else voiceInfo.UpdateResult(status:voiceStatus);
    }
    void UpdateMotionReadout(PadStatus pad)
    {
        var motion=(pad.MotionCount,pad.MotionSequence,pad.LastMotion);
        if (motion!=lastMotion) {
            // The status packet repeats the last motion at 10 Hz. Anchor the
            // time to its event frame, or the first status announcing it.
            bool newMotion=lastMotion.HasValue || unchecked(pad.Sequence-pad.MotionSequence)<=1;
            lastMotionTime=pad.LastMotion==0 || !newMotion ? null : pad.Received;
            lastMotion=motion;
        }
        if (pad.LastMotion==0) { gesture.UpdateResult(); return; }
        if (lastGestureFrame is SensorFrame frame && frame.Gesture==pad.LastMotion &&
            unchecked(frame.Sequence-pad.MotionSequence)<=1)
            lastMotionTime=frame.Timestamp;
        gesture.UpdateResult(SensorFrame.Names[pad.LastMotion],lastMotionTime);
    }
    void UpdateFrame() {
        if (device!=null)
            while(device.GestureEvents.TryDequeue(out var ev)) Feedback(ev);
        UpdatePad();
        if(cameraView!=null && !cameraView.IsDisposed)cameraView.UpdateFrame(device==null?null:Volatile.Read(ref device.Camera),device?.Connected==true);
        if(playback!=null) {
            if(playing) {
                var now=DateTime.UtcNow;playbackTime+=(now-playbackTick).TotalSeconds;playbackTick=now;
                while(playbackIndex<playback.Count && playback[playbackIndex].Seconds<=playbackTime) { current=playback[playbackIndex++].Frame;Present(current); }
                if(playbackIndex==playback.Count) playing=false;
            }
            playbackPause.Text=playing?"回放暂停":"回放继续";playbackPosition.Text=$"{playbackIndex}/{playback.Count} 帧";connection.Text="CSV 回放 · 非实时设备";return;
        }
        if(demo) { ShowDemoFrame(); return; }
        if(device==null) { connection.Text="未连接"; return; }
        while(device.Messages.TryDequeue(out var s)) Log(s);
        metrics.UpdateLatest();
        bool connected=device.Connected;
        bool streaming=device.Streaming;
        string status=!connected?"连接中或已断开（查看日志）":!streaming?"已暂停":(DateTime.UtcNow-device.LastFrameUtc).TotalSeconds>1?"无新帧，请读取状态":"采集中";
        connection.Text=status;
        pause.Text=streaming?"暂停采集":"继续采集";
        UpdateRates(connected,status);
    }
    void UpdateRates(bool connected,string status)
    {
        if (!connected) {
            receiveRate.Text=refreshRate.Text="—";
            Text=WindowTitle;
            return;
        }
        long now=Stopwatch.GetTimestamp();
        double elapsed=Stopwatch.GetElapsedTime(fpsAt,now).TotalSeconds;
        if (elapsed<1) return;
        long count=Interlocked.Read(ref device!.Frames);
        receiveRate.Text=$"{(count-lastCount)/elapsed:F1}";
        refreshRate.Text=$"{(paintedFrames-lastPaintCount)/elapsed:F1}";
        lastCount=count;
        lastPaintCount=paintedFrames;
        fpsAt=now;
        Text=$"Gesture Studio · {ports.Text} · {status} · 接收 {receiveRate.Text} / 刷新 {refreshRate.Text} FPS";
    }
    void WatchFrames(SensorConnection source)
    {
        const int capacity=3;
        // USB can deliver several frames together. Keep a small buffer for those bursts.
        var pending=Channel.CreateBounded<SensorFrame>(new BoundedChannelOptions(capacity) {
            SingleWriter=true, SingleReader=true, FullMode=BoundedChannelFullMode.DropOldest
        });
        int queued=0;

        void SchedulePaint()
        {
            if (Interlocked.Exchange(ref queued,1)!=0) return;
            try { BeginInvoke(PaintFrames); }
            catch (InvalidOperationException) { Volatile.Write(ref queued,0); }
        }

        void PaintFrames()
        {
            try {
                if (device!=source || closing) return;
                for (int i=0;i<capacity && pending.Reader.TryRead(out var frame);i++) {
                    current=frame;
                    Present(frame);
                    heatmap.Update();
                }
            } finally {
                Volatile.Write(ref queued,0);
                if (device==source && !closing && pending.Reader.TryPeek(out _)) SchedulePaint();
            }
        }

        source.FrameAvailable+=frame=> {
            pending.Writer.TryWrite(frame);
            SchedulePaint();
        };
    }
    void Present(SensorFrame f) {
        if (heatmap.Frame?.QuarterTurns!=f.QuarterTurns) ResetDisplayHistory();
        advanced?.UpdateSignal(f);
        heatmap.Processed=processing.Compensate || processing.LowPass || processing.HighPass || processing.Clamp;
        heatmap.Frame=f with { Pixels=processing.Apply(f.Pixels) };heatmap.Centroid=processing.Centroid;
        heatmap.AddMotionPoint(f);
        if(processing.Centroid is PointF point) { heatmap.Trail.Enqueue(point);while(heatmap.Trail.Count>120) heatmap.Trail.Dequeue(); }
        heatmap.Invalidate();
        if(device==null) Feedback(f);
        metrics.AcceptFrame(f);
        if(device==null) metrics.UpdateLatest();
    }
    void Feedback(SensorFrame f) {
        if(f.Gesture!=0) {
            if (device?.Pad?.MotionMode==true) {
                if (f.Gesture is (>=1 and <=7) or 13) lastGestureFrame=f;
            } else gesture.UpdateResult(f.GestureName,f.Timestamp);
            if((DateTime.UtcNow-feedbackAt).TotalMilliseconds>650) {
                feedbackAt=DateTime.UtcNow;
                if(beep) SystemSounds.Beep.Play();
                if(speak) try { speaker??=new SpeechSynthesizer();speaker.SpeakAsyncCancelAll();speaker.SpeakAsync(f.GestureName); } catch(Exception ex) { speak=false;Log("语音不可用："+ex.Message); }
            }
        }
    }
    void SaveImage() {
        if(current==null) { Log("尚无图像可保存"); return; }
        using var dialog=new SaveFileDialog { Filter="PNG 图像|*.png",FileName=$"gesture-{DateTime.Now:yyyyMMdd-HHmmss}.png" };
        if(dialog.ShowDialog()!=DialogResult.OK) return;
        try { using var bitmap=new Bitmap(heatmap.Width,heatmap.Height); heatmap.DrawToBitmap(bitmap,heatmap.ClientRectangle); bitmap.Save(dialog.FileName,ImageFormat.Png); Log("图像已保存："+dialog.FileName); } catch(Exception ex) { Log("保存失败："+ex.Message); }
    }
    void ToggleRecord() {
        if(device==null || !device.Connected) { Log("CSV 录制需要连接真实设备"); return; }
        try {
            if(recording) { device.Record(null); recording=false; recordButton.Text="开始 CSV 录制"; Log("CSV 已保存"); return; }
            using var dialog=new SaveFileDialog { Filter="CSV 数据|*.csv",FileName=$"frames-{DateTime.Now:yyyyMMdd-HHmmss}.csv" };
            if(dialog.ShowDialog()!=DialogResult.OK) return;
            device.Record(dialog.FileName); recording=true; recordButton.Text="停止录制"; Log("正在记录全部接收帧："+dialog.FileName);
        } catch(Exception ex) { Log("录制失败："+ex.Message); }
    }
}
