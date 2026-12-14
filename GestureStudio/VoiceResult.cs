using System.Buffers.Binary;
namespace GestureStudio;
public sealed record VoiceResult(uint Sequence,uint Tick,int ClassId,uint Confidence,int RawClass,uint InferenceUs,uint Flags,DateTime Received,bool Chinese=false) {
    public static readonly string[] Names=["UP","DOWN","LEFT","RIGHT","STOP","GO","YES","NO","ON","OFF","ONE","TWO","THREE","FOUR","FIVE","SIX","SEVEN","EIGHT","NINE","ZERO","Unknown"];
    static readonly string[] ChineseNames=["上","下","左","右","未知","静音"];
    public string Name=>(Chinese?ChineseNames:Names)[ClassId];
    public bool IsTest=>(Flags&1)!=0;
    public string Description=>IsTest && Chinese ? "中文方向模型自检通过" :
        $"麦克风{(IsTest?"自检":"")} · {Name} · {Confidence/100.0:F2}% · 推理 {InferenceUs} μs · 序号 {Sequence}";
    internal static int? ParseModeReply(string reply)
    {
        const string prefix="voice mode ";
        if (reply.StartsWith("OK ",StringComparison.Ordinal)) reply=reply[3..];
        return reply.Length==prefix.Length+1 && reply.StartsWith(prefix,StringComparison.Ordinal) &&
            reply[^1] is >= '0' and <= '3' ? reply[^1]-'0' : null;
    }
    public static VoiceResult? Parse(byte[] p,bool chinese=false) {
        if(p.Length!=28)return null;
        uint U(int offset)=>BinaryPrimitives.ReadUInt32LittleEndian(p.AsSpan(offset));
        uint id=U(8),confidence=U(12),raw=U(16),flags=U(24);
        uint count=(uint)(chinese?ChineseNames.Length:Names.Length);
        if(id>=count || raw>=count || confidence>10000 || flags>2 || (chinese && flags==2 && id>=4))return null;
        return new(U(0),U(4),(int)id,confidence,(int)raw,U(20),flags,DateTime.UtcNow,chinese);
    }
}
