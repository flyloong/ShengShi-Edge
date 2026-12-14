namespace GestureStudio;
internal static class Program
{
    [STAThread]
    static void Main(string[] args)
    {
        ApplicationConfiguration.Initialize();
        if(args.Length>0 && args[0]=="--selftest") { SelfTest.Run(args.Length>1?args[1]:"selftest.txt"); return; }
        if(args.Length>1 && args[0]=="--probe") { SelfTest.Probe(args[1],args.Length>2?args[2]:"probe.txt").GetAwaiter().GetResult(); return; }
        if(args.Length>1 && args[0]=="--probe-kws") { KwsProbe.Run(args[1],args.Length>2?args[2]:"kws-probe.txt").GetAwaiter().GetResult(); return; }
        using var form=new MainForm(args.Contains("--connect"),args.Contains("--range"));
        if(args.Length>1 && args[0]=="--preview-pad") { form.Show();form.PreviewPad(args[1]);form.Close();return; }
        if(args.Length>1 && args[0]=="--preview-range") { form.Show();form.PreviewRange(args[1]);form.Close();return; }
        if(args.Length>1 && args[0]=="--preview-advanced") { form.Show();form.PreviewAdvanced(args[1]);form.Close();return; }
        if(args.Length>1 && args[0]=="--preview") {
            form.Show(); form.ShowDemoFrame(); Application.DoEvents();
            using var bitmap=new Bitmap(form.Width,form.Height); form.DrawToBitmap(bitmap,new Rectangle(0,0,form.Width,form.Height)); bitmap.Save(args[1]); form.Close(); return;
        }
        Application.Run(form);
    }
}
