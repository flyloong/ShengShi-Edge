using System.Drawing.Drawing2D;
namespace GestureStudio;
public sealed class Heatmap : Control
{
    public SensorFrame? Frame;
    public bool Numbers=true, AutoRange=true;
    public int ScaleMin=0, ScaleMax=4000;
    public bool Processed;
    public bool Demo,Grid=true,CursorVisible,Trajectory;
    public int Palette,Interpolation=1;
    public PointF? Centroid;
    static readonly Color[] MulticolorStops=[Color.FromArgb(20,36,78),Color.FromArgb(22,110,170),Color.FromArgb(24,191,171),Color.FromArgb(245,209,74),Color.FromArgb(244,90,64)];
    Bitmap? colorBar;
    int colorBarPalette;
    PadStatus? padOverlay;
    readonly Queue<PointF> motionTrail=new();
    bool motionActive;
    internal void ClearMotionTrail() { motionTrail.Clear(); motionActive=false; }
    internal void SetPadOverlay(PadStatus? pad) {
        if (ReferenceEquals(padOverlay,pad)) return;
        if (pad?.MotionMode!=true) ClearMotionTrail();
        padOverlay=pad; Invalidate();
    }
    internal void AddMotionPoint(SensorFrame frame)
    {
        if (padOverlay?.MotionMode!=true) return;
        if (frame.State==0) { motionActive=false; return; }
        if (frame.X is < 0 or > 9 || frame.Y is < 0 or > 5) return;
        if (!motionActive) motionTrail.Clear();
        motionActive=true;
        motionTrail.Enqueue(new PointF(frame.X,frame.Y));
        if (motionTrail.Count>56) motionTrail.Dequeue();
    }
    public readonly Queue<PointF> Trail=new();
    public Color PixelColor(float v) { v=Math.Clamp(v,0,1); return Palette==1?Color.FromArgb((int)(v*255),0,0):Palette==2?Color.FromArgb((int)(v*255),(int)(v*255),(int)(v*255)):Map(v); }
    public Heatmap() { DoubleBuffered=true; ResizeRedraw=true; BackColor=Color.FromArgb(16,25,40); Dock=DockStyle.Fill; }
    public static Color Map(float x) {
        x=Math.Clamp(x,0,1);
        float v=x*4; int k=Math.Min(3,(int)v); float t=v-k;
        Color from=MulticolorStops[k],to=MulticolorStops[k+1];
        return Color.FromArgb((int)(from.R+(to.R-from.R)*t),(int)(from.G+(to.G-from.G)*t),(int)(from.B+(to.B-from.B)*t));
    }
    protected override void OnPaint(PaintEventArgs e) {
        var g=e.Graphics; g.SmoothingMode=SmoothingMode.AntiAlias;
        int turns=Frame?.QuarterTurns??0;
        Size view=SensorGrid.ViewSize(turns);
        int cols=view.Width, rows=view.Height;
        float cell=Math.Max(1,Math.Min((Width-64)/(float)cols,(Height-96)/(float)rows));
        float left=(Width-cell*cols)/2, top=32;
        int Pixel(int col,int row)=>Frame?.Pixels[SensorGrid.NativeIndex(col,row,turns)]??0;
        using var font=new Font("Segoe UI",Math.Clamp(cell/6,8,13));
        using var format=new StringFormat(StringFormat.GenericTypographic) {
            Alignment=StringAlignment.Center,LineAlignment=StringAlignment.Center,FormatFlags=StringFormatFlags.NoWrap
        };
        using var pixelFont=new Font(font.FontFamily,Math.Min(font.Size,Math.Max(4f,cell*.185f)));
        int min=AutoRange?(Frame?.Pixels.Min()??0):ScaleMin;
        int max=AutoRange?Math.Max(min+1,Frame?.Pixels.Max()??1):Math.Max(min+1,ScaleMax);
        using var brush=new SolidBrush(Color.FromArgb(31,44,65));
        for(int row=0;row<rows;row++) for(int col=0;col<cols;col++) {
            int v=Pixel(col,row);
            if (Frame!=null) brush.Color=PixelColor((v-min)/(float)(max-min));
            var r=new RectangleF(left+col*cell+(Grid?2:0),top+row*cell+(Grid?2:0),cell-(Grid?4:0),cell-(Grid?4:0)); g.FillRectangle(brush,r);
            if(Numbers && Frame!=null) g.DrawString(v.ToString(),pixelFont,Brushes.White,r,format);
        }
        for(int c=0;c<cols;c++) g.DrawString((c+1).ToString(),font,Brushes.LightSlateGray,new RectangleF(left+c*cell,8,cell,22),format);
        for(int r=0;r<rows;r++) g.DrawString((r+1).ToString(),font,Brushes.LightSlateGray,new RectangleF(left-27,top+r*cell,24,cell),format);
        if(Interpolation>1 && Frame!=null) {
            int w=cols*Interpolation,h=rows*Interpolation;
            using var bitmap=new Bitmap(w,h);
            for(int iy=0;iy<h;iy++) for(int ix=0;ix<w;ix++) {
                float px=ix*(cols-1f)/(w-1),py=iy*(rows-1f)/(h-1);int x0=(int)px,y0=(int)py,x1=Math.Min(cols-1,x0+1),y1=Math.Min(rows-1,y0+1);float tx=px-x0,ty=py-y0;
                float a=Pixel(x0,y0)*(1-tx)+Pixel(x1,y0)*tx,b=Pixel(x0,y1)*(1-tx)+Pixel(x1,y1)*tx;
                bitmap.SetPixel(ix,iy,PixelColor((a*(1-ty)+b*ty-min)/(max-min)));
            }
            g.InterpolationMode=InterpolationMode.NearestNeighbor;g.DrawImage(bitmap,new RectangleF(left,top,cols*cell,rows*cell));
            for(int row=0;row<rows;row++) for(int col=0;col<cols;col++) {
                if(Grid) g.DrawRectangle(Pens.DimGray,left+col*cell,top+row*cell,cell,cell);
                if(Numbers) g.DrawString(Pixel(col,row).ToString(),pixelFont,Brushes.White,new RectangleF(left+col*cell,top+row*cell,cell,cell),format);
            }
        }
        PointF ViewToScreen(PointF p)=>new(left+(p.X+.5f)*cell,top+(p.Y+.5f)*cell);
        PointF ToScreen(PointF p)=>ViewToScreen(SensorGrid.ToView(p,turns));
        DrawPadOverlay(g,ToScreen,ViewToScreen,view);
        if(Trajectory && Trail.Count>1) { using var pen=new Pen(Color.White,2);g.DrawLines(pen,Trail.Select(ToScreen).ToArray()); }
        if(CursorVisible && Centroid is PointF center) { var point=ToScreen(center);using var pen=new Pen(Color.White,3);g.DrawEllipse(pen,point.X-9,point.Y-9,18,18);g.DrawLine(pen,point.X-15,point.Y,point.X+15,point.Y);g.DrawLine(pen,point.X,point.Y-15,point.X,point.Y+15); }
        float y=top+rows*cell+16;
        DrawColorBar(g,new RectangleF(left,y,cell*cols,8));
        string label=Frame==null?"等待采集帧 · 连接设备或开启离线演示":$"{min}  ←  {(AutoRange?"每帧自动色阶":"固定色阶")}  →  {max}     ·     {(Demo?"演示数据（非硬件）":Processed?"PC 处理后像素值":"原始有符号像素值")}";
        g.DrawString(label,font,Brushes.LightGray,new RectangleF(12,y+14,Math.Max(1,Width-24),30),format);
        base.OnPaint(e);
    }

    void DrawColorBar(Graphics graphics,RectangleF bounds)
    {
        if (colorBar==null || colorBarPalette!=Palette) {
            colorBar?.Dispose();
            colorBar=new Bitmap(200,8);
            using var bar=Graphics.FromImage(colorBar);
            using var brush=new SolidBrush(Color.Black);
            for (int x=0;x<colorBar.Width;x++) {
                brush.Color=PixelColor(x/(colorBar.Width-1f));
                bar.FillRectangle(brush,x,0,1,colorBar.Height);
            }
            colorBarPalette=Palette;
        }
        graphics.DrawImage(colorBar,bounds);
    }

    protected override void Dispose(bool disposing)
    {
        if (disposing) colorBar?.Dispose();
        base.Dispose(disposing);
    }

    void DrawPadOverlay(Graphics graphics,Func<PointF,PointF> toScreen,Func<PointF,PointF> viewToScreen,Size view)
    {
        if (padOverlay is not PadStatus pad) return;
        if (pad.MotionMode)
        {
            if (motionTrail.Count>1)
            {
                using var pathLine=new Pen(Color.White,2);
                graphics.DrawLines(pathLine,motionTrail.Select(toScreen).ToArray());
            }
            if (motionActive && motionTrail.Count>0)
            {
                PointF tip=toScreen(motionTrail.Last());
                graphics.FillEllipse(Brushes.White,tip.X-4,tip.Y-4,8,8);
            }
            return;
        }
        const float enter=.34f, margin=.12f;
        using var line=new Pen(Color.FromArgb(195,Color.White),1) { DashStyle=DashStyle.Dash };
        using var fill=new SolidBrush(Color.FromArgb(55,Color.White));
        var previous=graphics.Save();
        var topLeft=viewToScreen(new(0,0)); var bottomRight=viewToScreen(new(view.Width-1,view.Height-1));
        graphics.SetClip(RectangleF.FromLTRB(topLeft.X,topLeft.Y,bottomRight.X,bottomRight.Y),CombineMode.Intersect);
        PointF MapPoint(float x,float y)=>viewToScreen(new((pad.CenterX+x*pad.SpanX)*(view.Width-1)/9000f,
                                                          (pad.CenterY+y*pad.SpanY)*(view.Height-1)/5000f));
        void Zone(byte direction,Func<float,float,PointF> rotate)
        {
            PointF[] polygon=[
                rotate(enter,-enter+margin),rotate(16,-16+margin),
                rotate(16,16-margin),rotate(enter,enter-margin)
            ];
            if (pad.Active==direction) graphics.FillPolygon(fill,polygon);
            graphics.DrawPolygon(line,polygon);
        }
        Zone(1,(a,b)=>MapPoint(b,-a)); Zone(2,(a,b)=>MapPoint(b,a));
        Zone(3,(a,b)=>MapPoint(-a,b)); Zone(4,MapPoint);
        graphics.Restore(previous);
        if (pad.Position is PointF position)
        {
            PointF point=toScreen(position);
            using var outline=new Pen(Color.Black,5);
            using var marker=new Pen(Color.White,2);
            graphics.DrawEllipse(outline,point.X-8,point.Y-8,16,16);
            graphics.DrawEllipse(marker,point.X-8,point.Y-8,16,16);
        }
    }
}
