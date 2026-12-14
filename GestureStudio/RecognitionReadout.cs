namespace GestureStudio;

internal sealed class RecognitionReadout : TableLayoutPanel
{
    readonly Font resultFont=new("Microsoft YaHei UI",22,FontStyle.Bold);
    readonly Label result, time, detail;

    public RecognitionReadout(string title,Color accent)
    {
        Width=322;
        Height=80;
        Margin=new Padding(5,2,0,4);
        BackColor=Color.FromArgb(245,248,252);
        Padding=new Padding(8,2,8,0);
        ColumnCount=2;
        RowCount=2;
        ColumnStyles.Add(new(SizeType.Percent,100));
        ColumnStyles.Add(new(SizeType.Absolute,108));
        RowStyles.Add(new(SizeType.Absolute,24));
        RowStyles.Add(new(SizeType.Percent,100));
        Controls.Add(new Label {
            Text=title, Dock=DockStyle.Fill, TextAlign=ContentAlignment.MiddleLeft
        },0,0);
        detail=new Label {
            Dock=DockStyle.Fill, TextAlign=ContentAlignment.MiddleRight
        };
        Controls.Add(detail,1,0);
        result=new Label {
            Text="—", AccessibleName=title, Font=resultFont, ForeColor=accent,
            Dock=DockStyle.Fill, TextAlign=ContentAlignment.MiddleLeft, AutoEllipsis=true
        };
        time=new Label {
            Text="—", AccessibleName=title+"时间", Dock=DockStyle.Fill,
            TextAlign=ContentAlignment.MiddleRight, ForeColor=Color.FromArgb(79,97,117)
        };
        Controls.Add(result,0,1);
        Controls.Add(time,1,1);
    }

    public void UpdateResult(string name="—",DateTimeOffset? timestamp=null,string status="")
    {
        if (result.Text!=name) result.Text=name;
        string clock=timestamp?.ToLocalTime().ToString("HH:mm:ss")??"—";
        if (time.Text!=clock) time.Text=clock;
        if (detail.Text!=status) detail.Text=status;
    }

    protected override void Dispose(bool disposing)
    {
        base.Dispose(disposing);
        if (disposing) resultFont.Dispose();
    }
}
