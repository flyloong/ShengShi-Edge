using System.Buffers.Binary;
namespace GestureStudio;
public sealed record WirePacket(byte Type, byte Channel, ushort Sequence, byte[] Payload);
public sealed class WireDecoder {
    readonly List<byte> buffer=new();
    public long Rejected {get;private set;}
    public static uint Crc(ReadOnlySpan<byte> data) { uint c=uint.MaxValue;foreach(byte b in data){c^=b;for(int i=0;i<8;i++)c=(c>>1)^((c&1)!=0?0xedb88320u:0);}return ~c; }
    public static byte[] Encode(byte type,byte channel,ushort seq,byte[] payload) {
        if(payload.Length>600)throw new ArgumentException("Packet too long");
        byte[] b=new byte[payload.Length+16];b[0]=0xa5;b[1]=0x5a;b[2]=0xc3;b[3]=0x3c;b[4]=1;b[5]=type;b[6]=channel;
        BinaryPrimitives.WriteUInt16LittleEndian(b.AsSpan(8),seq);BinaryPrimitives.WriteUInt16LittleEndian(b.AsSpan(10),(ushort)payload.Length);
        payload.CopyTo(b,12);BinaryPrimitives.WriteUInt32LittleEndian(b.AsSpan(12+payload.Length),Crc(b.AsSpan(4,8+payload.Length)));return b;
    }
    public List<WirePacket> Feed(ReadOnlySpan<byte> data) {
        List<WirePacket> packets=new();
        foreach(byte x in data) {
            buffer.Add(x);
            while(buffer.Count>=12) {
                int n=buffer[10]|buffer[11]<<8;
                if(buffer[0]!=0xa5 || buffer[1]!=0x5a || buffer[2]!=0xc3 || buffer[3]!=0x3c || buffer[4]!=1 || buffer[7]!=0 || n>600) {buffer.RemoveAt(0);Rejected++;continue;}
                if(buffer.Count<n+16)break;
                byte[] b=buffer.GetRange(0,n+16).ToArray();
                if(BinaryPrimitives.ReadUInt32LittleEndian(b.AsSpan(n+12))!=Crc(b.AsSpan(4,n+8))) {buffer.RemoveAt(0);Rejected++;continue;}
                packets.Add(new(b[5],b[6],BinaryPrimitives.ReadUInt16LittleEndian(b.AsSpan(8)),b.AsSpan(12,n).ToArray()));buffer.RemoveRange(0,n+16);
            }
        }
        return packets;
    }
}
public sealed record CameraFrame(uint Sequence,int Width,int Height,byte[] Pixels,DateTime Received);
public sealed class CameraAssembler {
    byte[]? data;uint frame;int received,width,height;
    public long Rejected {get;private set;}
    public CameraFrame? Accept(byte[] p) {
        if(p.Length<=16){Rejected++;return null;}
        uint id=BinaryPrimitives.ReadUInt32LittleEndian(p);int w=BinaryPrimitives.ReadUInt16LittleEndian(p.AsSpan(4)),h=BinaryPrimitives.ReadUInt16LittleEndian(p.AsSpan(6));
        uint off=BinaryPrimitives.ReadUInt32LittleEndian(p.AsSpan(8)),total=BinaryPrimitives.ReadUInt32LittleEndian(p.AsSpan(12));
        if(w<1 || h<1 || w>352 || h>352 || total!=(uint)(w*h*2) || off>total || p.Length-16>total-off) {Rejected++;data=null;return null;}
        if(off==0) {data=new byte[total];frame=id;received=0;width=w;height=h;}
        if(data==null || frame!=id || received!=off || data.Length!=total || w!=width || h!=height) {Rejected++;data=null;return null;}
        p.AsSpan(16).CopyTo(data.AsSpan(received));received+=p.Length-16;
        if(received!=data.Length)return null;
        var result=new CameraFrame(id,width,height,data,DateTime.UtcNow);data=null;return result;
    }
}
