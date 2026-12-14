namespace GestureStudio;

internal static class SensorGrid
{
    public static Size ViewSize(int turns) => (turns&1)==0 ? new(10,6) : new(6,10);

    public static PointF ToView(PointF point, int turns) => turns switch
    {
        1 => new(5-point.Y, point.X),
        2 => new(9-point.X, 5-point.Y),
        3 => new(point.Y, 9-point.X),
        _ => point
    };

    public static int NativeIndex(int col, int row, int turns) => turns switch
    {
        1 => (5-col)*10+row,
        2 => (5-row)*10+9-col,
        3 => col*10+9-row,
        _ => row*10+col
    };
}
