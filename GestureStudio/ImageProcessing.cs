namespace GestureStudio;
// PC display processing only. Coefficients are per displayed frame.
public sealed class ImageProcessing
{
    public bool Estimate, Compensate, LowPass, HighPass, Clamp, Center;
    public float BiasAlpha=.5f, LowAlpha=.9f, HighAlpha=.05f, Divisor=6, Threshold=100;
    readonly float[] bias=new float[60], low=new float[60], background=new float[60];
    bool initialized,biasReady;
    public PointF? Centroid { get; private set; }
    public void Reset() { Array.Clear(bias); Array.Clear(low); Array.Clear(background); initialized=biasReady=false; Centroid=null; }
    public short[] Apply(short[] input) {
        float[] values=new float[60];
        for(int i=0;i<60;i++) {
            float v=input[i];
            if(Estimate) bias[i]=biasReady?bias[i]+BiasAlpha*(v-bias[i]):v;
            if(Compensate) v-=bias[i];
            if(!initialized) { low[i]=v; background[i]=v; }
            low[i]=LowAlpha*low[i]+(1-LowAlpha)*v;
            if(LowPass) v=low[i];
            background[i]+=HighAlpha*(v-background[i]);
            if(HighPass) v-=background[i];
            values[i]=v;
        }
        initialized=true; if(Estimate) biasReady=true;
        if(Clamp) { float limit=Math.Max(0,values.Max())/Math.Max(1,Divisor); for(int i=0;i<60;i++) if(values[i]<limit) values[i]=0; }
        double sum=0,x=0,y=0;
        for(int i=0;i<60;i++) if(values[i]>Math.Max(0,Threshold)) { sum+=values[i];x+=(i%10)*values[i];y+=(i/10)*values[i]; }
        Centroid=Center && sum>0?new PointF((float)(x/sum),(float)(y/sum)):null;
        return values.Select(v=>(short)Math.Clamp(MathF.Round(v),short.MinValue,short.MaxValue)).ToArray();
    }
}
