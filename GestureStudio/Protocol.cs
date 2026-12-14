using System.Buffers.Binary;
using System.Globalization;
namespace GestureStudio;

public sealed record SensorFrame(byte Gesture, byte State, short Maximum, byte Led, float X, float Y,
    float Rotation, float Dx, float Dy, int RegionX, int RegionY, uint Linger, uint Sequence, short[] Pixels)
{
    public byte Samples { get; init; }
    public byte QuarterTurns { get; init; }
    public DateTimeOffset Timestamp { get; init; }=DateTimeOffset.UtcNow;
    public static readonly string[] Names = ["无手势", "单击", "顺时针旋转", "逆时针旋转", "向左挥动", "向右挥动", "向上挥动", "向下挥动", "保留", "挥手唤醒", "停留点击", "像素过载", "算法错误", "双击"];
    public string GestureName => Names[Gesture];
    internal static readonly string CsvHeader = "utc,sequence,gesture,state,x,y,rotation_degrees,maxpixel," +
        string.Join(",",Enumerable.Range(0,60).Select(i=>$"p{i/10}_{i%10}")) + ",quarter_turns";
    public string Csv() => string.Join(",", new object[] { Timestamp.ToString("O"), Sequence, Gesture, State, X.ToString("R",CultureInfo.InvariantCulture), Y.ToString("R",CultureInfo.InvariantCulture), Rotation.ToString("R",CultureInfo.InvariantCulture), Maximum }.Concat(Pixels.Cast<object>()).Append(QuarterTurns));
}

public sealed class FrameDecoder
{
    readonly List<byte> buffer = new();
    public long RejectedBytes { get; private set; }
    public void Clear() => buffer.Clear();
    public List<SensorFrame> Feed(ReadOnlySpan<byte> data)
    {
        foreach(byte b in data) buffer.Add(b);
        List<SensorFrame> frames = new();
        while(buffer.Count >= 160)
        {
            if(buffer[0]!=255 || buffer[1]!=255) { buffer.RemoveAt(0); RejectedBytes++; continue; }
            byte[] b=buffer.GetRange(0,160).ToArray();
            float x=BitConverter.ToSingle(b,10), y=BitConverter.ToSingle(b,15), r=BitConverter.ToSingle(b,20), dx=BitConverter.ToSingle(b,24), dy=BitConverter.ToSingle(b,28);
            if(b[2]>=SensorFrame.Names.Length || b[3]>2 || !float.IsFinite(x) || !float.IsFinite(y) || !float.IsFinite(r) || !float.IsFinite(dx) || !float.IsFinite(dy))
            { buffer.RemoveAt(0); RejectedBytes++; continue; }
            short[] pixels=new short[60];
            for(int i=0;i<60;i++) pixels[i]=BinaryPrimitives.ReadInt16BigEndian(b.AsSpan(40+2*i,2));
            frames.Add(new(b[2],b[3],BinaryPrimitives.ReadInt16BigEndian(b.AsSpan(6,2)),b[8],x,y,r,dx,dy,
                b[14]==255?-1:b[14],b[19]==255?-1:b[19],BinaryPrimitives.ReadUInt32LittleEndian(b.AsSpan(32,4)),BinaryPrimitives.ReadUInt32LittleEndian(b.AsSpan(36,4)),pixels) { Samples=b[4], QuarterTurns=b[9]<=3?b[9]:(byte)0 });
            buffer.RemoveRange(0,160);
        }
        return frames;
    }
}
