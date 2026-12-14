using System.Text.RegularExpressions;
namespace GestureStudio;
internal static class KwsProbe {
    static uint Field(string s,string key){var m=Regex.Match(s,@"\b"+key+@"=(\d+)");if(!m.Success)throw new Exception("Missing "+key+": "+s);return uint.Parse(m.Groups[1].Value);}
    static void Check(bool ok,string message){if(!ok)throw new Exception(message);}
    public static async Task Run(string port,string output) {
        var device=new SensorConnection();var log=new List<string>();device.Start(port);
        async Task<string> Command(string c){var s=await device.Command(c);log.Add(c+" -> "+s);Check(!s.StartsWith("ERR"),s);return s;}
        try {
            await Task.Delay(2500);Check(device.Connected,"handshake failed");
            var first=await Command("kws status");Check(Field(first,"selftest")==1 && Field(first,"error")==0,"boot model selftest/init");
            long testBefore=device.VoiceTestEvents;await Command("kws test");await Task.Delay(500);
            Check(device.VoiceTestEvents>testBefore,"missing TEST event on channel 3");
            await Command("kws off");await Task.Delay(200);var off=await Command("kws status");
            await Task.Delay(350);var off2=await Command("kws status");Check(Field(off,"samples")==Field(off2,"samples") && Field(off2,"state")==4,"microphone off did not stop acquisition");
            await Command("kws threshold 95");Check(Field(await Command("kws status"),"threshold")==95,"threshold command");await Command("kws threshold 91");
            await Command("kws vad 200 90");var vad=await Command("kws status");Check(Field(vad,"vad_high")==200 && Field(vad,"vad_low")==90,"VAD setting");
            Check((await device.Command("kws vad 90 200")).StartsWith("ERR"),"invalid VAD accepted");await Command("kws vad 350 100");
            await Command("kws on");await Task.Delay(2500);var active=await Command("kws status");
            Check(Field(active,"samples")>Field(off2,"samples")+30000,"microphone sample clock not advancing");
            long gestureBefore=device.Frames,cameraBefore=device.CameraFrames;
            await Command("camera on");await Task.Delay(15000);await Command("camera off");
            var last=await Command("kws status");await Command("status");await Command("rtos");
            Check(Field(last,"error")==0 && Field(last,"rx_drop")==0 && Field(last,"fifo_overrun")==0,"audio error/overrun");
            Check(device.Frames>gestureBefore+100 && device.CameraFrames>cameraBefore,"three-way acquisition failed");
            Check(device.Rejected==0,"serial framing errors");
            log.Add($"PASS: KWS selftest/control/audio sampling + camera={device.CameraFrames-cameraBefore}, gesture={device.Frames-gestureBefore}, voiceEvents={device.VoiceEvents}, testEvents={device.VoiceTestEvents}, rejected={device.Rejected}");
            log.Add("Physical spoken-word accuracy requires an interactive microphone test; TEST events are not speech recognition evidence.");
        }catch(Exception ex){log.Add("FAIL: "+ex.Message);Environment.ExitCode=1;}
        finally{await device.StopAsync();while(device.Messages.TryDequeue(out var s))log.Add(s);File.WriteAllLines(output,log);}
    }
}
