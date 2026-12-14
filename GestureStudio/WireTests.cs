using System.Buffers.Binary;
namespace GestureStudio;
internal static class WireTests {
    static void Check(bool b,string message){if(!b)throw new Exception("v2: "+message);}
    internal static void Run(){
        Check(WireDecoder.Crc("123456789"u8)==0xcbf43926,"CRC standard vector");
        var body=Enumerable.Range(0,600).Select(x=>(byte)x).ToArray();var packet=WireDecoder.Encode(4,2,65535,body);var decoder=new WireDecoder();var found=new List<WirePacket>();
        foreach(byte x in packet)found.AddRange(decoder.Feed(new[]{x}));Check(found.Count==1 && found[0].Payload.SequenceEqual(body)&&found[0].Sequence==65535,"fragmented max packet");
        var bad=(byte[])packet.Clone();bad[32]^=1;Check(new WireDecoder().Feed(bad.Concat(packet).ToArray()).Count==1,"CRC rejection and recovery");
        var invalid=(byte[])packet.Clone();invalid[10]=invalid[11]=255;Check(new WireDecoder().Feed(invalid.Concat(packet).ToArray()).Count==1,"length bound");
        byte[] pixels=new byte[8192];new Random(9).NextBytes(pixels);
        byte[] Chunk(uint id,int offset){var p=new byte[528];BinaryPrimitives.WriteUInt32LittleEndian(p,id);BinaryPrimitives.WriteUInt16LittleEndian(p.AsSpan(4),64);BinaryPrimitives.WriteUInt16LittleEndian(p.AsSpan(6),64);BinaryPrimitives.WriteUInt32LittleEndian(p.AsSpan(8),(uint)offset);BinaryPrimitives.WriteUInt32LittleEndian(p.AsSpan(12),8192);pixels.AsSpan(offset,512).CopyTo(p.AsSpan(16));return p;}
        var assembler=new CameraAssembler();CameraFrame? image=null;
        for(int i=0;i<8192;i+=512)image=assembler.Accept(Chunk(1,i));Check(image!=null&&image.Pixels.SequenceEqual(pixels),"image assembly");
        assembler=new();assembler.Accept(Chunk(2,0));for(int i=1024;i<8192;i+=512)Check(assembler.Accept(Chunk(2,i))==null,"missing chunk must discard image");
        for(int i=0;i<8192;i+=512)image=assembler.Accept(Chunk(3,i));Check(image!=null&&image.Sequence==3,"recover next image");
        using var bitmap=CameraForm.Render(new CameraFrame(1,2,1,new byte[]{0xf8,0,0x07,0xe0},DateTime.UtcNow));Check(bitmap.GetPixel(0,0).R==255&&bitmap.GetPixel(1,0).G==255,"RGB565 endianness");
        var mixed=WireDecoder.Encode(2,0,2,"OK"u8.ToArray()).Concat(WireDecoder.Encode(4,1,3,new byte[160])).Concat(packet).ToArray();
        Check(new WireDecoder().Feed(mixed).Select(p=>p.Channel).SequenceEqual(new byte[]{0,1,2}),"multiplex channels");
        var voice=new byte[28];
        BinaryPrimitives.WriteUInt32LittleEndian(voice,7);BinaryPrimitives.WriteUInt32LittleEndian(voice.AsSpan(8),4);
        BinaryPrimitives.WriteUInt32LittleEndian(voice.AsSpan(12),9750);BinaryPrimitives.WriteUInt32LittleEndian(voice.AsSpan(16),4);
        BinaryPrimitives.WriteUInt32LittleEndian(voice.AsSpan(24),2);
        var result=VoiceResult.Parse(voice);Check(result!=null && result.Name=="STOP" && result.Confidence==9750 && !result.IsTest,"voice event");
        Check(VoiceResult.ParseModeReply("voice mode 1")==1 && VoiceResult.ParseModeReply("OK voice mode 3")==3 &&
            VoiceResult.ParseModeReply("ERR voice mode -10")==null && VoiceResult.ParseModeReply("voice mode 4")==null,
            "read and set voice profile acknowledgement");
        voice[24]=1;Check(VoiceResult.Parse(voice)!.IsTest,"selftest must be distinct from microphone");
        voice[8]=21;Check(VoiceResult.Parse(voice)==null,"voice invalid class");voice[8]=20;
        BinaryPrimitives.WriteUInt32LittleEndian(voice.AsSpan(12),10001);Check(VoiceResult.Parse(voice)==null,"voice confidence bound");
        var pad=new byte[28];
        byte[] padHeader=[1,11,4,4,0x4f,0x4f,67,3];
        padHeader.CopyTo(pad,0);
        BinaryPrimitives.WriteUInt32LittleEndian(pad.AsSpan(8),987);
        BinaryPrimitives.WriteInt16LittleEndian(pad.AsSpan(12),7600);
        BinaryPrimitives.WriteInt16LittleEndian(pad.AsSpan(14),2500);
        BinaryPrimitives.WriteInt32LittleEndian(pad.AsSpan(16),-150);
        BinaryPrimitives.WriteUInt32LittleEndian(pad.AsSpan(20),25);
        BinaryPrimitives.WriteUInt32LittleEndian(pad.AsSpan(24),13);
        var direction=PadStatus.Parse(pad);
        Check(direction is { Active:4, Applied:true, Mode:"RF24", Sequence:987, Peak:-150 } &&
              direction.Position==new PointF(7.6f,2.5f),"direction snapshot with active HID");
        pad[5]=0;
        Check(PadStatus.Parse(pad) is { Applied:false },"ACK must match requested key");
        pad[2]=5;
        Check(PadStatus.Parse(pad)==null && PadStatus.Parse(pad.AsSpan(0,27))==null,"malformed direction records");
        Array.Resize(ref pad,36);
        pad[0]=2; pad[2]=4;
        BinaryPrimitives.WriteUInt16LittleEndian(pad.AsSpan(28),4900);
        BinaryPrimitives.WriteUInt16LittleEndian(pad.AsSpan(30),2050);
        BinaryPrimitives.WriteUInt16LittleEndian(pad.AsSpan(32),2800);
        BinaryPrimitives.WriteUInt16LittleEndian(pad.AsSpan(34),1450);
        Check(PadStatus.Parse(pad) is { CenterX:4900, CenterY:2050, SpanX:2800, SpanY:1450 },"direction zone mapping");
        BinaryPrimitives.WriteUInt16LittleEndian(pad.AsSpan(34),0);
        Check(PadStatus.Parse(pad)==null,"invalid direction zone radius");
        BinaryPrimitives.WriteUInt16LittleEndian(pad.AsSpan(34),1450);
        Array.Resize(ref pad,48);
        pad[0]=3; pad[37]=2; pad[38]=1;
        BinaryPrimitives.WriteUInt32LittleEndian(pad.AsSpan(40),17);
        BinaryPrimitives.WriteUInt32LittleEndian(pad.AsSpan(44),986);
        for(byte gesture=2;gesture<=7;gesture++) {
            pad[36]=gesture;
            Check(PadStatus.Parse(pad) is { MotionMode:true, AlgorithmState:2, MotionCount:17, MotionSequence:986 } motion
                  && motion.LastMotion==gesture, "motion event payload");
        }
        pad[36]=9;
        Check(PadStatus.Parse(pad)==null,"unexpected dynamic gesture in motion payload");
        pad[36]=2;
        Array.Resize(ref pad,60);
        pad[0]=4; pad[56]=5; pad[57]=1;
        BinaryPrimitives.WriteUInt16LittleEndian(pad.AsSpan(48),200);
        BinaryPrimitives.WriteUInt16LittleEndian(pad.AsSpan(50),176);
        BinaryPrimitives.WriteUInt32LittleEndian(pad.AsSpan(52),3);
        Check(PadStatus.Parse(pad) is { MinimumSpeed:200, LastSpeed:176, SlowSwipes:3,
            LastSwipe:5, LastSwipeRejected:true },"swipe speed telemetry");
        pad[57]=2;
        Check(PadStatus.Parse(pad)==null,"invalid swipe speed telemetry");
        pad[57]=1;
        Array.Resize(ref pad,64);
        pad[0]=5; pad[62]=3;
        BinaryPrimitives.WriteUInt16LittleEndian(pad.AsSpan(60),325);
        Check(PadStatus.Parse(pad) is { MinimumSpeed:200, MinimumSpeedY:325, Orientation:3 },"axis settings telemetry");
        pad[62]=4;
        Check(PadStatus.Parse(pad)==null,"invalid orientation settings");
        Array.Resize(ref pad,72);
        pad[0]=6; pad[62]=3;
        BinaryPrimitives.WriteUInt16LittleEndian(pad.AsSpan(64),50);
        BinaryPrimitives.WriteUInt16LittleEndian(pad.AsSpan(66),350);
        BinaryPrimitives.WriteUInt16LittleEndian(pad.AsSpan(68),250);
        BinaryPrimitives.WriteUInt16LittleEndian(pad.AsSpan(70),19600);
        Check(PadStatus.Parse(pad) is { Optics:{ Integration:50, Start:350, Hold:250, PeriodUs:19600 } },"optical tuning telemetry");
        BinaryPrimitives.WriteUInt16LittleEndian(pad.AsSpan(68),350);
        Check(PadStatus.Parse(pad)==null,"invalid optical thresholds");
        BinaryPrimitives.WriteUInt16LittleEndian(pad.AsSpan(68),250);
        Array.Resize(ref pad,80);
        pad[0]=7; pad[72]=63; pad[73]=1;
        BinaryPrimitives.WriteUInt32LittleEndian(pad.AsSpan(76),4);
        Check(PadStatus.Parse(pad) is { ReverseRatio:63, ReturnRejected:true, ReturnSwipes:4,
            Optics:{Integration:50} }, "reverse speed ratio telemetry");
        pad[72]=151;
        Check(PadStatus.Parse(pad)==null,"invalid reverse speed ratio");
        Array.Resize(ref pad,88);
        pad[0]=8; pad[36]=13; pad[72]=90; pad[80]=9; pad[81]=1;
        BinaryPrimitives.WriteUInt32LittleEndian(pad.AsSpan(84),230400);
        Check(PadStatus.Parse(pad) is { LastMotion:13, ReverseRatio:90, ExtraGestures:9, PixelStride:1, DebugBaud:230400 }, "gesture switches and full frame telemetry");
        pad[80]=16;
        Check(PadStatus.Parse(pad)==null,"invalid gesture switches");
        Array.Resize(ref pad,92);
        pad[0]=9; pad[80]=0; pad[88]=1; pad[89]=3; pad[90]=6;
        BinaryPrimitives.WriteUInt32LittleEndian(pad.AsSpan(84),921600);
        Check(PadStatus.Parse(pad) is { HandDirections:true, DirectionSource:3, VoiceState:6, DebugBaud:921600 }, "combined direction telemetry");
        pad[89]=0;
        Check(PadStatus.Parse(pad)==null,"invalid direction source");
        var chinese=new byte[28];
        BinaryPrimitives.WriteUInt32LittleEndian(chinese.AsSpan(8),2);
        BinaryPrimitives.WriteUInt32LittleEndian(chinese.AsSpan(24),2);
        Check(VoiceResult.Parse(chinese,true) is { Chinese:true, Name:"左", IsTest:false }, "Chinese direction voice event");
        var doubleClickFrame=new byte[160];
        doubleClickFrame[0]=doubleClickFrame[1]=255; doubleClickFrame[2]=13;
        Check(new FrameDecoder().Feed(doubleClickFrame).Single().GestureName=="双击","double-click frame");
        var orientedFrame=new byte[160]; orientedFrame[0]=orientedFrame[1]=255; orientedFrame[9]=3;
        Check(new FrameDecoder().Feed(orientedFrame).Single().QuarterTurns==3,"frame orientation");
        for(int turns=0;turns<4;turns++) {
            var size=SensorGrid.ViewSize(turns);
            Check(size==((turns&1)==0?new Size(10,6):new Size(6,10)),"view dimensions");
            for(int i=0;i<60;i++) {
                var view=SensorGrid.ToView(new PointF(i%10,i/10),turns);
                Check(view.X>=0 && view.X<size.Width && view.Y>=0 && view.Y<size.Height &&
                      SensorGrid.NativeIndex((int)view.X,(int)view.Y,turns)==i,"grid rotation inverse");
            }
        }
        Check(SensorGrid.ToView(new PointF(0,0),1)==new PointF(5,0) &&
              SensorGrid.ToView(new PointF(0,0),3)==new PointF(0,9),"clockwise orientation corners");
    }
}
