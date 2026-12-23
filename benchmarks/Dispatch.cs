using System;

// Virtual, interface and delegate calls.
interface IShape
{
    int Area();
}

abstract class Shape : IShape
{
    public abstract int Area();
    public virtual int Sides() { return 0; }
}

sealed class Square : Shape
{
    int side;
    public Square(int side) { this.side = side; }
    public override int Area() { return side * side; }
    public override int Sides() { return 4; }
}

sealed class Rect : Shape
{
    int w;
    int h;
    public Rect(int w, int h) { this.w = w; this.h = h; }
    public override int Area() { return w * h; }
    public override int Sides() { return 4; }
}

class Dispatch
{
    static int Twice(int x) { return x * 2; }

    static void Main(string[] args)
    {
        int scale = args.Length > 0 ? int.Parse(args[0]) : 1;
        int n = 500000 * scale;
        Shape[] shapes = new Shape[] { new Square(3), new Rect(2, 5) };
        IShape[] ishapes = new IShape[] { new Square(4), new Rect(3, 3) };
        Func<int, int> twice = Twice;
        int k = 7;
        Func<int, int> closure = x => x + k;
        long sum = 0;
        for (int i = 0; i < n; i++)
        {
            Shape s = shapes[i & 1];
            sum += s.Area() + s.Sides();
        }
        Console.WriteLine("virtual " + sum);
        sum = 0;
        for (int i = 0; i < n; i++)
        {
            sum += ishapes[i & 1].Area();
        }
        Console.WriteLine("interface " + sum);
        sum = 0;
        for (int i = 0; i < n; i++)
        {
            sum += twice(i) + closure(i);
        }
        Console.WriteLine("delegate " + sum);
    }
}
