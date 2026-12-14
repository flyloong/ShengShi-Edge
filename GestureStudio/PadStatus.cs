using System.Buffers.Binary;

namespace GestureStudio;

internal sealed record OpticalSettings(ushort Integration, ushort Start, ushort Hold, ushort PeriodUs);

internal sealed record PadStatus(
    byte Flags, byte Candidate, byte Active, byte Usage, byte AckKey, byte AckFlags,
    byte StableFrames, uint Sequence, short X, short Y, int Peak, uint AckAge,
    uint AckCount, DateTime Received, ushort CenterX=4500, ushort CenterY=2500,
    ushort SpanX=4500, ushort SpanY=2500, bool MotionMode=false, byte LastMotion=0,
    byte AlgorithmState=0, uint MotionCount=0, uint MotionSequence=0,
    ushort? MinimumSpeed=null, ushort LastSpeed=0, uint SlowSwipes=0,
    byte LastSwipe=0, bool LastSwipeRejected=false, ushort? MinimumSpeedY=null,
    byte? Orientation=null, OpticalSettings? Optics=null, byte? ReverseRatio=null,
    bool ReturnRejected=false, uint ReturnSwipes=0, byte? ExtraGestures=null,
    byte? PixelStride=null, uint? DebugBaud=null, bool? HandDirections=null,
    byte? DirectionSource=null, byte? VoiceState=null)
{
    public bool Enabled => (Flags & 1) != 0;
    public bool Tracking => (Flags & 2) != 0;
    public bool Testing => (Flags & 4) != 0;
    public bool UartReady => (Flags & 8) != 0;
    public bool AckFresh => AckCount > 0 && AckAge < 250;
    public bool RadioReady => AckFresh && (AckFlags & 1) != 0;
    public bool Applied => RadioReady && (AckFlags & 2) != 0 && AckKey == Usage;
    public string Mode => !AckFresh ? "—" : (AckFlags & 64) != 0 ? "RF24" : "BLE";
    public PointF? Position => !Tracking ? null : new PointF(X / 1000f, Y / 1000f);
    public int ViewQuarterTurns => Orientation is 1 or 3 ? Orientation.Value : 0;

    public static string Direction(byte value) => value switch
    {
        1 => "↑", 2 => "↓", 3 => "←", 4 => "→", _ => "松开"
    };

    public static string Key(byte usage) => usage switch
    {
        0x52 => "↑", 0x51 => "↓", 0x50 => "←", 0x4f => "→", _ => "松开"
    };

    static bool ValidKey(byte value) => value == 0 || value is >= 0x4f and <= 0x52;

    public static PadStatus? Parse(ReadOnlySpan<byte> data)
    {
        bool original = data.Length == 28 && data[0] == 1;
        bool combined = data.Length == 92 && data[0] == 9;
        bool extras = combined || (data.Length == 88 && data[0] == 8);
        bool reverse = extras || (data.Length == 80 && data[0] == 7);
        bool optical = reverse || (data.Length == 72 && data[0] == 6);
        bool settings = optical || (data.Length == 64 && data[0] == 5);
        bool speed = settings || (data.Length == 60 && data[0] == 4);
        bool motion = speed || (data.Length == 48 && data[0] == 3);
        bool mapped = motion || (data.Length == 36 && data[0] == 2);
        if ((!original && !mapped) || data[1] > 15 ||
            data[2] > 4 || data[3] > 4 || !ValidKey(data[4]) || !ValidKey(data[5]) || data[7] > 3)
            return null;
        short x = BinaryPrimitives.ReadInt16LittleEndian(data[12..]);
        short y = BinaryPrimitives.ReadInt16LittleEndian(data[14..]);
        if ((data[1] & 2) != 0 && (x is < 0 or > 9000 || y is < 0 or > 5000)) return null;
        var status = new PadStatus(data[1], data[2], data[3], data[4], data[5], data[6], data[7],
            BinaryPrimitives.ReadUInt32LittleEndian(data[8..]), x, y,
            BinaryPrimitives.ReadInt32LittleEndian(data[16..]),
            BinaryPrimitives.ReadUInt32LittleEndian(data[20..]),
            BinaryPrimitives.ReadUInt32LittleEndian(data[24..]), DateTime.UtcNow);
        if (!mapped) return status;
        ushort cx=BinaryPrimitives.ReadUInt16LittleEndian(data[28..]);
        ushort cy=BinaryPrimitives.ReadUInt16LittleEndian(data[30..]);
        ushort sx=BinaryPrimitives.ReadUInt16LittleEndian(data[32..]);
        ushort sy=BinaryPrimitives.ReadUInt16LittleEndian(data[34..]);
        if (cx is < 1000 or > 8000 || cy is < 700 or > 4300 ||
            sx is < 800 or > 9000 || sy is < 600 or > 5000) return null;
        status = status with { CenterX=cx, CenterY=cy, SpanX=sx, SpanY=sy };
        if (!motion) return status;
        if ((data[36]!=0 && data[36] is not (>=2 and <=7) && !(extras && (data[36] is 1 or 13))) ||
            data[37]>2 || data[38]>1 || data[39]!=0) return null;
        status = status with {
            LastMotion=data[36], AlgorithmState=data[37], MotionMode=data[38]!=0,
            MotionCount=BinaryPrimitives.ReadUInt32LittleEndian(data[40..]),
            MotionSequence=BinaryPrimitives.ReadUInt32LittleEndian(data[44..])
        };
        if (!speed) return status;
        ushort minimum=BinaryPrimitives.ReadUInt16LittleEndian(data[48..]);
        if (minimum>1000 || (data[56]!=0 && data[56] is not (>=4 and <=7)) ||
            data[57]>1 || data[58]!=0 || data[59]!=0) return null;
        status = status with {
            MinimumSpeed=minimum, LastSpeed=BinaryPrimitives.ReadUInt16LittleEndian(data[50..]),
            SlowSwipes=BinaryPrimitives.ReadUInt32LittleEndian(data[52..]),
            LastSwipe=data[56], LastSwipeRejected=data[57]==1
        };
        if (!settings) return status;
        ushort minimumY=BinaryPrimitives.ReadUInt16LittleEndian(data[60..]);
        if (minimumY>1000 || data[62]>3 || data[63]!=0) return null;
        status = status with { MinimumSpeedY=minimumY, Orientation=data[62] };
        if (!optical) return status;
        ushort integration=BinaryPrimitives.ReadUInt16LittleEndian(data[64..]);
        ushort start=BinaryPrimitives.ReadUInt16LittleEndian(data[66..]);
        ushort hold=BinaryPrimitives.ReadUInt16LittleEndian(data[68..]);
        ushort period=BinaryPrimitives.ReadUInt16LittleEndian(data[70..]);
        if (integration is not (25 or 50) || hold<51 || hold>=start || start>4095 ||
            period is <9000 or >30000) return null;
        status = status with { Optics=new OpticalSettings(integration,start,hold,period) };
        if (!reverse) return status;
        if (data[72]>150 || data[73]>1 || (data[73]==1 && !status.LastSwipeRejected) ||
            data[74]!=0 || data[75]!=0) return null;
        status = status with { ReverseRatio=data[72], ReturnRejected=data[73]==1,
            ReturnSwipes=BinaryPrimitives.ReadUInt32LittleEndian(data[76..]) };
        if (!extras) return status;
        uint baud=BinaryPrimitives.ReadUInt32LittleEndian(data[84..]);
        if (data[80]>15 || data[82]!=0 || data[83]!=0 ||
            baud is not (115200 or 230400 or 460800 or 921600) ||
            data[81]!=(baud==115200?2:1)) return null;
        status = status with { ExtraGestures=data[80], PixelStride=data[81], DebugBaud=baud };
        if (!combined) return status;
        if (data[88]>1 || data[89] is <1 or >3 || data[90]>6 || data[91]!=0) return null;
        return status with { HandDirections=data[88]==1, DirectionSource=data[89], VoiceState=data[90] };
    }
}
