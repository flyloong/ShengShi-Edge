namespace GestureStudio;

internal sealed class FrameReadout : TableLayoutPanel
{
    readonly Label sequence, state, maximum, led, x, y, rotation, samples, regionX, regionY, linger;
    readonly Font numberFont=new("Consolas",10);
    SensorFrame? latest,displayed;

    public FrameReadout()
    {
        Width=322;
        Height=148;
        Margin=new Padding(5,3,0,9);
        ColumnCount=4;
        RowCount=6;
        GrowStyle=TableLayoutPanelGrowStyle.FixedSize;
        ColumnStyles.Add(new(SizeType.Absolute,86));
        ColumnStyles.Add(new(SizeType.Absolute,90));
        ColumnStyles.Add(new(SizeType.Absolute,82));
        ColumnStyles.Add(new(SizeType.Absolute,64));
        for (int row=0;row<RowCount;row++) RowStyles.Add(new(SizeType.Absolute,24));

        sequence=Field("帧序号",0,0);
        state=Field("算法状态",2,0);
        maximum=Field("最大像素",0,1);
        led=Field("LED",2,1);
        x=Field("位置 X",0,2);
        y=Field("位置 Y",2,2);
        rotation=Field("旋转 (°)",0,3);
        samples=Field("样本 N",2,3);
        regionX=Field("区域 X",0,4);
        regionY=Field("区域 Y",2,4);
        linger=Field("停留 (ms)",0,5);
    }

    Label Field(string title,int column,int row)
    {
        Controls.Add(new Label {
            Text=title, Dock=DockStyle.Fill, Margin=new Padding(3,0,0,0),
            TextAlign=ContentAlignment.MiddleLeft, ForeColor=Color.FromArgb(79,97,117)
        },column,row);
        var number=new Label {
            Text="—", AccessibleName=title, Dock=DockStyle.Fill, Font=numberFont,
            Margin=new Padding(0,0,10,0), TextAlign=ContentAlignment.MiddleRight
        };
        Controls.Add(number,column+1,row);
        return number;
    }

    public void AcceptFrame(SensorFrame frame) => latest=frame;

    public void UpdateLatest()
    {
        if (latest is not SensorFrame frame || ReferenceEquals(frame,displayed)) return;
        displayed=frame;
        PointF position=frame.X>=0 && frame.Y>=0
            ? SensorGrid.ToView(new(frame.X,frame.Y),frame.QuarterTurns)
            : new(-1,-1);
        Set(sequence,frame.Sequence.ToString("N0"));
        Set(state,frame.State.ToString());
        Set(maximum,frame.Maximum.ToString());
        Set(led,frame.Led.ToString());
        Set(x,position.X.ToString("F2"));
        Set(y,position.Y.ToString("F2"));
        Set(rotation,frame.Rotation.ToString("F1"));
        Set(samples,frame.Samples.ToString());
        Set(regionX,frame.RegionX.ToString());
        Set(regionY,frame.RegionY.ToString());
        Set(linger,frame.Linger.ToString());
    }

    public void Clear()
    {
        latest=displayed=null;
        foreach (var number in new[] {sequence,state,maximum,led,x,y,rotation,samples,regionX,regionY,linger})
            Set(number,"—");
    }

    static void Set(Label field,string value)
    {
        if (field.Text!=value) field.Text=value;
    }

    protected override void Dispose(bool disposing)
    {
        base.Dispose(disposing);
        if (disposing) numberFont.Dispose();
    }
}
