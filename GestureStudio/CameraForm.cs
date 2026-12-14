using System.Drawing.Imaging;
namespace GestureStudio;
public sealed class CameraForm:Form {
    readonly PictureBox picture=new(){Dock=DockStyle.Fill,SizeMode=PictureBoxSizeMode.Zoom,BackColor=Color.FromArgb(20,25,32)};
    readonly Label info=new(){Dock=DockStyle.Bottom,Height=52,Text="等待摄像头图像 · MAX25405 可同时采集",Padding=new Padding(8)};
    CameraFrame? shown;
    public CameraForm(Func<string,Task> send) {
        Text="摄像头 · OV7692";ClientSize=new Size(620,580);MinimumSize=new Size(520,420);
        Font=new Font("Microsoft YaHei UI",10);
        var bar=new FlowLayoutPanel(){Dock=DockStyle.Top,Height=85,Padding=new Padding(6)};
        void Add(string label,string cmd){var b=new Button(){Text=label,AutoSize=true};b.Click+=async(_,_)=>{b.Enabled=false;try{await send(cmd);}finally{b.Enabled=true;}};bar.Controls.Add(b);}
        Add("拍摄一帧","camera snap");Add("连续采集","camera on");Add("停止摄像头","camera off");Add("摄像头状态","camera status");Add("RTOS 状态","rtos");
        var save=new Button(){Text="保存 PNG",AutoSize=true};save.Click+=(_,_)=>{
            if(picture.Image==null)return;using var d=new SaveFileDialog(){Filter="PNG|*.png",FileName=$"camera-{DateTime.Now:yyyyMMdd-HHmmss}.png"};
            if(d.ShowDialog()==DialogResult.OK)try{picture.Image.Save(d.FileName,ImageFormat.Png);}catch(Exception ex){MessageBox.Show(ex.Message);}
        };bar.Controls.Add(save);Controls.Add(picture);Controls.Add(info);Controls.Add(bar);
        FormClosed+=async(_,_)=>{picture.Image?.Dispose();await send("camera off");};
    }
    public static Bitmap Render(CameraFrame frame) {
        var bitmap=new Bitmap(frame.Width,frame.Height);
        for(int y=0;y<frame.Height;y++)for(int x=0;x<frame.Width;x++) {
            int i=(y*frame.Width+x)*2,v=frame.Pixels[i]*256+frame.Pixels[i+1];
            bitmap.SetPixel(x,y,Color.FromArgb(((v>>11)&31)*255/31,((v>>5)&63)*255/63,(v&31)*255/31));
        }
        return bitmap;
    }
    public void UpdateFrame(CameraFrame? frame,bool connected) {
        if(frame!=null && !ReferenceEquals(frame,shown)){var next=Render(frame);var old=picture.Image;picture.Image=next;old?.Dispose();shown=frame;}
        info.Text=shown==null?"等待摄像头图像 · 64×64 RGB565":$"{(connected?"已连接":"已断开，保留最后图像")} · {shown.Width}×{shown.Height} RGB565 · 帧 {shown.Sequence}\r\n最后接收 {shown.Received.ToLocalTime():HH:mm:ss.fff} · 图像已放大显示";
    }
}
