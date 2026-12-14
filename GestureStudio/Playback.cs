using System.Globalization;
namespace GestureStudio;
public sealed record RecordedFrame(double Seconds,SensorFrame Frame);
public static class Playback
{
    public static List<RecordedFrame> Load(string path) {
        if(new FileInfo(path).Length>128*1024*1024) throw new InvalidDataException("单个回放文件限制为 128MB");
        using var reader=new StreamReader(path);string? header=reader.ReadLine();
        if(header==null || !header.StartsWith("utc,sequence,gesture,state,x,y,rotation_degrees,maxpixel,")) throw new InvalidDataException("不是 Gesture Studio 原始 CSV");
        bool hasOrientation=header.EndsWith(",quarter_turns",StringComparison.Ordinal);
        var frames=new List<RecordedFrame>(); DateTimeOffset? start=null;double previous=0;string? line;
        while((line=reader.ReadLine())!=null) {
            if(string.IsNullOrWhiteSpace(line)) continue;
            var c=line.Split(',');if(c.Length!=(hasOrientation?69:68)) throw new InvalidDataException($"第 {frames.Count+2} 行列数不正确");
            var utc=DateTimeOffset.Parse(c[0],CultureInfo.InvariantCulture);start??=utc;double seconds=(utc-start.Value).TotalSeconds;
            if(seconds<previous) throw new InvalidDataException("时间戳必须递增");previous=seconds;
            float F(int i) { float v=float.Parse(c[i],CultureInfo.InvariantCulture);if(!float.IsFinite(v)) throw new InvalidDataException("非有限浮点值");return v; }
            byte gesture=byte.Parse(c[2]),state=byte.Parse(c[3]);if(gesture>=SensorFrame.Names.Length || state>2) throw new InvalidDataException("帧状态无效");
            byte turns=hasOrientation?byte.Parse(c[68]):(byte)0;
            if (turns>3) throw new InvalidDataException("传感器朝向无效");
            var frame=new SensorFrame(gesture,state,short.Parse(c[7]),0,F(4),F(5),F(6),0,0,-1,-1,0,uint.Parse(c[1]),c.Skip(8).Take(60).Select(short.Parse).ToArray()) { QuarterTurns=turns, Timestamp=utc };
            frames.Add(new(seconds,frame));if(frames.Count>200000) throw new InvalidDataException("回放最多 200000 帧");
        }
        if(frames.Count==0) throw new InvalidDataException("文件无数据帧");return frames;
    }
}
