using System.Collections.Concurrent;
using System.Diagnostics;
using System.IO.Ports;
using System.Text;
namespace GestureStudio;

public sealed class SensorConnection
{
    readonly ConcurrentQueue<(string command,TaskCompletionSource<string> result)> commands=new();
    readonly CancellationTokenSource cancel=new();
    readonly object recordLock=new();
    StreamWriter? recording;
    Task? worker;
    public volatile bool Connected, Streaming;
    public SensorFrame? Latest;
    public event Action<SensorFrame>? FrameAvailable;
    public readonly ConcurrentQueue<SensorFrame> GestureEvents=new();
    public long Frames, Rejected;
    public DateTime LastFrameUtc;
    public readonly ConcurrentQueue<string> Messages=new();
    public void Log(string s) { Messages.Enqueue($"{DateTime.Now:HH:mm:ss}  {s}"); while(Messages.Count>200) Messages.TryDequeue(out _); }
    public void Start(string port,int baud=115200) => worker=Task.Run(()=>Run(port,baud));
    public Task<string> Command(string command)
    {
        if(!Connected) return Task.FromException<string>(new IOException("设备未连接"));
        if(commands.Count>=16) return Task.FromException<string>(new IOException("命令队列已满"));
        var tcs=new TaskCompletionSource<string>(TaskCreationOptions.RunContinuationsAsynchronously);
        commands.Enqueue((command,tcs)); return tcs.Task;
    }
    static string ReadText(SerialPort port,int milliseconds)
    {
        var text=new StringBuilder(); var clock=Stopwatch.StartNew();
        while(clock.ElapsedMilliseconds<milliseconds) { text.Append(port.ReadExisting()); Thread.Sleep(10); }
        return text.ToString().Trim();
    }
    public void Record(string? file)
    {
        lock(recordLock) {
            recording?.Dispose(); recording=null;
            if(file!=null) {
                recording=new StreamWriter(file,false,new UTF8Encoding(true));
                recording.WriteLine(SensorFrame.CsvHeader);
            }
        }
    }
    public CameraFrame? Camera;
    public VoiceResult? Voice;
    int voiceMode=-1;
    internal int VoiceMode => Volatile.Read(ref voiceMode);
    internal PadStatus? Pad;
    public long VoiceEvents;
    public long VoiceTestEvents;
    public long CameraFrames;
    void Run(string name,int baud)
    {
        using var port=new SerialPort(name,baud,Parity.None,8,StopBits.One) { ReadTimeout=40,WriteTimeout=1000,Handshake=Handshake.None,DtrEnable=false,RtsEnable=false,NewLine="\n",ReadBufferSize=65536 };
        var wire=new WireDecoder();var gestureDecoder=new FrameDecoder();var cameraDecoder=new CameraAssembler();
        ushort seq=0;
        TaskCompletionSource<string>? outstanding=null;ushort outstandingId=0;DateTime deadline=DateTime.MinValue;
        string pendingCommand="";
        void WriteCommand(string text,ushort id) {var packet=WireDecoder.Encode(1,0,id,Encoding.ASCII.GetBytes(text));port.Write(packet,0,packet.Length);}
        void Handle(WirePacket packet) {
            if(packet.Type==2 && packet.Channel==0) {
                string response=Encoding.UTF8.GetString(packet.Payload).Trim();
                if(outstanding!=null && packet.Sequence==outstandingId) {
                    if(!response.StartsWith("ERR")) {
                        if(pendingCommand=="stream off")Streaming=false;
                        if(pendingCommand=="stream on")Streaming=true;
                        if((pendingCommand=="voice mode" || pendingCommand.StartsWith("voice mode ",StringComparison.Ordinal)) &&
                            VoiceResult.ParseModeReply(response) is int mode) Volatile.Write(ref voiceMode,mode);
                    }
                    Log(pendingCommand+" → "+response);outstanding.TrySetResult(response);outstanding=null;
                }
            } else if(packet.Type==3 && packet.Channel==0) Log(Encoding.UTF8.GetString(packet.Payload).Trim());
            else if(packet.Type==4 && packet.Channel==1 && packet.Payload.Length==160) {
                gestureDecoder.Clear();
                foreach(var frame in gestureDecoder.Feed(packet.Payload)) {
                    Volatile.Write(ref Latest,frame);Interlocked.Increment(ref Frames);LastFrameUtc=DateTime.UtcNow;
                    if(frame.Gesture!=0) {Log($"手势：{frame.GestureName} · 帧 {frame.Sequence}");GestureEvents.Enqueue(frame);while(GestureEvents.Count>120)GestureEvents.TryDequeue(out _);}
                    lock(recordLock){recording?.WriteLine(frame.Csv());}
                    FrameAvailable?.Invoke(frame);
                }
            } else if(packet.Type==3 && packet.Channel is 3 or 5) {
                var voice=VoiceResult.Parse(packet.Payload,packet.Channel==5);
                if(voice!=null) {
                    if (!voice.Chinese || !voice.IsTest) Volatile.Write(ref Voice,voice);
                    Interlocked.Increment(ref VoiceEvents);
                    if (voice.IsTest) Interlocked.Increment(ref VoiceTestEvents);
                    Log("语音："+voice.Description);
                }
            } else if(packet.Type==3 && packet.Channel==4) {
                if(PadStatus.Parse(packet.Payload) is PadStatus pad) {
                    var previous=Volatile.Read(ref Pad);
                    Volatile.Write(ref Pad,pad);
                    if(previous!=null && (pad.Active!=previous.Active || pad.Usage!=previous.Usage))
                        Log($"方向判定 {PadStatus.Direction(pad.Active)} · HID {PadStatus.Key(pad.Usage)} · 帧 {pad.Sequence}");
                }
            } else if(packet.Type==4 && packet.Channel==2) {
                var frame=cameraDecoder.Accept(packet.Payload);
                if(frame!=null){Volatile.Write(ref Camera,frame);Interlocked.Increment(ref CameraFrames);}
            }
            Rejected=wire.Rejected+cameraDecoder.Rejected;
        }
        try {
            port.Open();
            // A previous client may have left the board in binary mode. A framed ping
            // probes that state without injecting arbitrary text into a binary parser.
            WriteCommand("ping",++seq);var probe=Stopwatch.StartNew();bool binary=false;byte[] bytes=new byte[8192];
            while(probe.ElapsedMilliseconds<500) {
                if(port.BytesToRead==0){Thread.Sleep(5);continue;}
                int n=port.Read(bytes,0,Math.Min(bytes.Length,port.BytesToRead));
                foreach(var packet in wire.Feed(bytes.AsSpan(0,n))) if(packet.Type==2 && packet.Sequence==seq && Encoding.ASCII.GetString(packet.Payload).Contains("ack"))binary=true;
                if(binary)break;
            }
            if(!binary) {
                port.WriteLine("");port.WriteLine("stream off");Thread.Sleep(150);port.DiscardInBuffer();
                port.WriteLine("ver");string version=ReadText(port,350);string excerpt=version.Length>160?version[..160]+"…":version;Log(excerpt);
                if(!version.Contains("FreeRTOS dual-core port 2.0"))throw new IOException("未收到固件版本：请检查固件/波特率；若连续出现 *，断开 USB 和其他供电后重连。回复："+excerpt);
                port.WriteLine("proto 2");string hello=ReadText(port,200);
                if(!hello.Contains("PROTO 2 READY"))throw new IOException("协议协商失败："+hello);
                wire=new WireDecoder();
            }
            Connected=true;Streaming=false;
            // Use the same acknowledged command path for initial state and UI requests.
            Command("camera off");Command("events off");Command("stream on");Command("status");Command("rtos");Command("voice mode");
            Log($"协议 v2 已连接 · {baud} · CRC32 · 手势与摄像头复用");
            DateTime lastPacket=DateTime.UtcNow;long rejectedAtLastPacket=wire.Rejected;
            while(!cancel.IsCancellationRequested) {
                if(outstanding==null && commands.TryDequeue(out var request)) {
                    pendingCommand=request.command=="!pause"?"stream off":request.command=="!resume"?"stream on":request.command;
                    outstanding=request.result;outstandingId=++seq;deadline=DateTime.UtcNow.AddSeconds(2);WriteCommand(pendingCommand,outstandingId);
                }
                int n=0;try{n=port.Read(bytes,0,Math.Min(bytes.Length,Math.Max(1,port.BytesToRead)));}catch(TimeoutException){}
                foreach(var packet in wire.Feed(bytes.AsSpan(0,n))) {Handle(packet);lastPacket=DateTime.UtcNow;rejectedAtLastPacket=wire.Rejected;}
                Rejected=wire.Rejected+cameraDecoder.Rejected;
                if(wire.Rejected-rejectedAtLastPacket>256 && DateTime.UtcNow-lastPacket>TimeSpan.FromSeconds(2))
                    throw new IOException("连续收到无效串口数据（可能是重复 *）：已停止显示新数据。请完整断电重连，并检查 USB 串口链路。");
                if(outstanding!=null && DateTime.UtcNow>deadline){outstanding.TrySetException(new TimeoutException("命令应答超时："+pendingCommand));outstanding=null;Log("命令超时；未自动重试，避免重复执行");}
            }
        } catch(Exception ex){Log("连接/采集错误："+ex.Message);}
        finally {
            Connected=false;Streaming=false;
            try{if(port.IsOpen && Volatile.Read(ref stopping)==0){if(Pad!=null)WriteCommand("pad off",++seq);WriteCommand("camera off",++seq);WriteCommand("stream off",++seq);}}catch{}
            outstanding?.TrySetException(new IOException("连接已关闭"));
            while(commands.TryDequeue(out var request))request.result.TrySetException(new IOException("连接已关闭"));
            try{Record(null);}catch(Exception ex){Log("CSV 保存失败："+ex.Message);}
            Log("串口已释放");
        }
    }
    int stopping;
    public async Task StopAsync() {
        if(Interlocked.Exchange(ref stopping,1)==0) {
            if(Connected) try {
                if(Volatile.Read(ref Pad)!=null) await Command("pad off").WaitAsync(TimeSpan.FromSeconds(3));
                await Command("camera off").WaitAsync(TimeSpan.FromSeconds(3));
                await Command("stream off").WaitAsync(TimeSpan.FromSeconds(3));
                await Command("events off").WaitAsync(TimeSpan.FromSeconds(3));
                // Keep the receive worker alive while queued UART/USB bytes drain.
                await Task.Delay(350);
            } catch(Exception ex){Log("停止数据流未确认："+ex.Message);}
            cancel.Cancel();
        }
        if(worker!=null) await worker;
    }
}
