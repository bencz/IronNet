using System;

// Value-type locals, arguments and return values.
struct Vec
{
    public int X;
    public int Y;

    public Vec(int x, int y)
    {
        X = x;
        Y = y;
    }

    public int Dot(Vec other)
    {
        return X * other.X + Y * other.Y;
    }
}

class Structs
{
    static Vec Add(Vec a, Vec b)
    {
        return new Vec(a.X + b.X, a.Y + b.Y);
    }

    static void Main(string[] args)
    {
        int scale = args.Length > 0 ? int.Parse(args[0]) : 1;
        int n = 300000 * scale;
        Vec v = new Vec(0, 0);
        Vec d = new Vec(1, 2);
        long dot = 0;
        for (int i = 0; i < n; i++)
        {
            v = Add(v, d);
            dot += v.Dot(d);
        }
        Vec local;
        local.X = 0;
        local.Y = 0;
        for (int i = 0; i < n; i++)
        {
            local.X += i;
            local.Y += local.X & 7;
        }
        Console.WriteLine("structs " + v.X + " " + v.Y + " " + dot + " " + local.X + " " + local.Y);
    }
}
