using System.Buffers.Binary;
namespace GestureStudio;
internal static class SelfTest
{
    static void Check(bool ok,string message) { if(!ok) throw new Exception(message); }
    internal static void Run(string output) {
        try {
            WireTests.Run();
            var bytes=new byte[160]; bytes[0]=bytes[1]=255; bytes[2]=4; bytes[3]=1; bytes[14]=bytes[19]=255;
            BinaryPrimitives.WriteUInt32LittleEndian(bytes.AsSpan(36),1234); BitConverter.GetBytes(2.5f).CopyTo(bytes,10);
            for(int i=0;i<60;i++) BinaryPrimitives.WriteInt16BigEndian(bytes.AsSpan(40+2*i), (short)(i-30));
            var decoder=new FrameDecoder(); Check(decoder.Feed(bytes.AsSpan(0,79)).Count==0,"fragment");
            var frames=decoder.Feed(bytes.AsSpan(79)); Check(frames.Count==1 && frames[0].Sequence==1234 && frames[0].Pixels[0]==-30 && frames[0].Pixels[59]==29 && frames[0].X==2.5 && frames[0].RegionX==-1,"decode");
            Check(decoder.Feed(bytes.Concat(bytes).ToArray()).Count==2,"coalesced");
            var invalid=(byte[])bytes.Clone(); invalid[2]=99;
            Check(new FrameDecoder().Feed(new byte[]{1,2,3}.Concat(invalid).Concat(bytes).ToArray()).Count==1,"resync");
            BitConverter.GetBytes(float.NaN).CopyTo(invalid,10); invalid[2]=0;
            Check(new FrameDecoder().Feed(invalid).Count==0,"NaN");
            var random=new Random(41); var stream=Enumerable.Range(0,80).SelectMany(_=>bytes).ToArray(); decoder=new(); int count=0;
            for(int i=0;i<stream.Length;) { int n=Math.Min(random.Next(1,250),stream.Length-i); count+=decoder.Feed(stream.AsSpan(i,n)).Count;i+=n; }
            Check(count==80,"random chunk boundaries");
            var proc=new ImageProcessing { Estimate=true };var constant=Enumerable.Repeat((short)100,60).ToArray();proc.Apply(constant);proc.Estimate=false;proc.Compensate=true;
            Check(proc.Apply(constant).All(v=>v==0),"bias subtraction");
            proc=new ImageProcessing { LowPass=true,LowAlpha=.5f };proc.Apply(new short[60]);Check(proc.Apply(constant)[0]==50,"low pass step");
            proc=new ImageProcessing { HighPass=true };Check(proc.Apply(constant).All(v=>v==0),"high pass DC rejection");
            proc=new ImageProcessing { Center=true,Threshold=10,Clamp=true,Divisor=6 };var spot=new short[60];spot[24]=600;spot[0]=50;var processed=proc.Apply(spot);
            Check(processed[0]==0 && proc.Centroid==new PointF(4,2),"clamp and COM");
            string csv=Path.ChangeExtension(output,"csv");
            var swivel=frames[0] with { QuarterTurns=3 };
            File.WriteAllText(csv,SensorFrame.CsvHeader+"\n"+swivel.Csv()+"\n");
            var replay=Playback.Load(csv);
            Check(replay.Count==1 && replay[0].Frame.QuarterTurns==3 && replay[0].Frame.Pixels.SequenceEqual(frames[0].Pixels),"rotated CSV replay");
            var legacy=frames[0].Csv().Split(',').Take(68);
            File.WriteAllText(csv,SensorFrame.CsvHeader[..SensorFrame.CsvHeader.LastIndexOf(',')]+"\n"+string.Join(",",legacy)+"\n");
            Check(Playback.Load(csv)[0].Frame.QuarterTurns==0,"legacy CSV replay");
            File.WriteAllText(output,"PASS: v2 CRC32, framing, multiplex, camera assembly/loss recovery, RGB565, direction/ACK decoding; bias, low/high pass, clamp, COM, CSV replay; fragmented/coalesced frames, signed BE pixels, LE floats, sequence, invalid header/NaN rejection, resync, 80 random-chunk frames\n");
        } catch(Exception ex) { File.WriteAllText(output,"FAIL: "+ex); Environment.ExitCode=1; }
    }
    internal static async Task Probe(string port,string output) {
        var device=new SensorConnection(); var log=new List<string>(); device.Start(port);
        try {
            await Task.Delay(2500); Check(device.Connected,"connection/handshake failed");
            log.Add(await device.Command("status"));
            string csv=Path.ChangeExtension(output,"csv"); device.Record(csv); await Task.Delay(1000); device.Record(null);
            string[] lines=File.ReadAllLines(csv); Check(lines.Length>10 && lines.All(l=>l.Split(',').Length==69),"CSV rows/columns");
            log.Add($"CSV PASS: {lines.Length-1} frames, 69 columns"); await Task.Delay(2000);
            var f=Volatile.Read(ref device.Latest); Check(device.Frames>10 && f!=null,"no frames");
            log.Add($"frames={device.Frames}; sequence={f!.Sequence}; pixels={f.Pixels.Length}; maximum={f.Maximum}; rejected={device.Rejected}");
            await device.Command("!pause"); long paused=device.Frames; await Task.Delay(200); Check(device.Frames==paused,"pause");
            log.Add(await device.Command("reg read 1 6")); await device.Command("!resume"); await Task.Delay(300); Check(device.Frames>paused,"resume");
            long gesturesBefore=device.Frames;long camerasBefore=device.CameraFrames;
            log.Add(await device.Command("camera on"));
            await Task.Delay(15000);
            log.Add(await device.Command("camera off"));
            Check(device.CameraFrames>camerasBefore,"no camera frames");
            Check(device.Frames>gesturesBefore+100,"gesture acquisition blocked by camera");
            var camera=Volatile.Read(ref device.Camera)!;Check(camera.Pixels.Length==8192,"camera size");
            using(var image=CameraForm.Render(camera))image.Save(Path.ChangeExtension(output,"png"));
            log.Add($"cameraFrames={device.CameraFrames-camerasBefore}; gestureFramesDuringCamera={device.Frames-gesturesBefore}; rejected={device.Rejected}; distinctCameraBytes={camera.Pixels.Distinct().Count()}");
            log.Add(await device.Command("rtos"));log.Add(await device.Command("status"));
            Check(device.Rejected==0,"transport corrupt packets");
            log.Add("PASS: hardware handshake, frames, status command during stream, pause, register read, resume");
        } catch(Exception ex) { log.Add("FAIL: "+ex.Message); Environment.ExitCode=1; }
          finally {
              log.Add($"Final counters: gesture={device.Frames}, camera={device.CameraFrames}, rejected={device.Rejected}");
              var lastCamera=Volatile.Read(ref device.Camera);
              if(lastCamera!=null) {using var image=CameraForm.Render(lastCamera);image.Save(Path.ChangeExtension(output,"png"));log.Add($"Last camera: distinct bytes={lastCamera.Pixels.Distinct().Count()}");}
              await device.StopAsync(); while(device.Messages.TryDequeue(out var line)) log.Add(line); File.WriteAllLines(output,log);
          }
    }
}
