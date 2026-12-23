using System;
using System.Collections.Generic;

struct Point
{
    public int X;
    public int Y;

    public Point(int x, int y)
    {
        X = x;
        Y = y;
    }

    public void Move(int dx, int dy)
    {
        X += dx;
        Y += dy;
    }

    public int Sum() { return X + Y; }

    public override string ToString() { return "(" + X.ToString() + ", " + Y.ToString() + ")"; }
}

struct Wide
{
    public long A;
    public long B;
    public long C;
    public double D;
}

struct Tiny
{
    public byte B;
    public bool Flag;
    public char C;
}

struct Named
{
    public string Name;
    public int Count;
    public Point Where;
    public object Tag;
}

interface IArea
{
    int Area();
}

struct Rect : IArea
{
    public int Width;
    public int Height;

    public int Area() { return Width * Height; }
}

class Shelf
{
    public Point Spot;
    public Named Label;
    public static Wide s_wide;
    public static Named s_named;
}

class IrValueTest
{
    static Point Make(int x, int y) { return new Point(x, y); }

    static Point Add(Point a, Point b) { return new Point(a.X + b.X, a.Y + b.Y); }

    static Point Moved(Point p, int d)
    {
        p.Move(d, d);
        return p;
    }

    static int SumThroughCopy(Point p)
    {
        Point copy = p;
        copy.X = 100;
        return p.X + copy.X;
    }

    static Wide MakeWide(long seed)
    {
        Wide w;
        w.A = seed;
        w.B = seed * 2;
        w.C = seed * 3;
        w.D = seed / 4.0;
        return w;
    }

    static long WideTotal(Wide w) { return w.A + w.B + w.C + (long)(w.D * 4); }

    static Tiny MakeTiny(byte b, bool flag, char c)
    {
        Tiny t = new Tiny();
        t.B = b;
        t.Flag = flag;
        t.C = c;
        return t;
    }

    static string DescribeTiny(Tiny t) { return t.B.ToString() + " " + t.Flag.ToString() + " " + t.C.ToString(); }

    static Named MakeNamed(string name, int count)
    {
        Named n = new Named();
        n.Name = name + "!";
        n.Count = count;
        n.Where = new Point(count, -count);
        n.Tag = new List<int> { count, count + 1 };
        return n;
    }

    static string DescribeNamed(Named n)
    {
        List<int> tag = (List<int>)n.Tag;
        return n.Name + " " + n.Count.ToString() + " " + n.Where.ToString() + " " + tag.Count.ToString() + " " + tag[1].ToString();
    }

    static void Reset(ref Point p) { p = default(Point); }

    static void Swap(ref Point a, ref Point b)
    {
        Point t = a;
        a = b;
        b = t;
    }

    static int ArraySum(Point[] points)
    {
        int total = 0;
        for (int i = 0; i < points.Length; i++)
        {
            total += points[i].X * 10 + points[i].Y;
        }
        return total;
    }

    static void ArrayStore(Point[] points, int index, Point value) { points[index] = value; }

    static void ArrayMove(Point[] points, int index) { points[index].Move(1, 1); }

    static Point FieldOf(Shelf shelf) { return shelf.Spot; }

    static void SetField(Shelf shelf, Point p) { shelf.Spot = p; }

    static string LabelName(Shelf shelf) { return shelf.Label.Name; }

    static int LabelWhereY(Shelf shelf) { return shelf.Label.Where.Y; }

    static void SetStatics(long seed, string name)
    {
        Shelf.s_wide = MakeWide(seed);
        Shelf.s_named = MakeNamed(name, (int)seed);
    }

    static long StaticWide() { return WideTotal(Shelf.s_wide); }

    static string StaticNamed() { return DescribeNamed(Shelf.s_named); }

    static object BoxPoint(Point p) { return p; }

    static Point UnboxPoint(object o) { return (Point)o; }

    static int UnboxSum(object o) { return ((Point)o).Sum(); }

    static int AreaOf(IArea shape) { return shape.Area(); }

    static int BoxedArea(Rect r) { return AreaOf(r); }

    static KeyValuePair<string, int> Pair(string key, int value) { return new KeyValuePair<string, int>(key, value); }

    static string PairText(KeyValuePair<string, int> pair) { return pair.Key + "=" + pair.Value.ToString(); }

    static string DictionaryText()
    {
        Dictionary<string, Point> map = new Dictionary<string, Point>();
        map["a"] = new Point(1, 2);
        map["b"] = new Point(3, 4);
        Point found;
        string text = map.TryGetValue("b", out found) ? found.ToString() : "missing";
        return text + " " + map["a"].Sum().ToString();
    }

    static Point OldMake(int x, int y)
    {
        try
        {
            return new Point(x, y);
        }
        finally
        {
            x = 0;
        }
    }

    static int OldSum(Point p)
    {
        try
        {
            return p.Sum();
        }
        finally
        {
            p.X = 0;
        }
    }

    static int AcrossEngines(int x)
    {
        Point p = OldMake(x, x + 1);
        return OldSum(Add(p, p));
    }

    static string Churn(int rounds)
    {
        Named last = default(Named);
        for (int i = 0; i < rounds; i++)
        {
            Named n = MakeNamed("item" + i.ToString(), i);
            object boxed = n;
            last = (Named)boxed;
        }
        return DescribeNamed(last);
    }

    static string TypeName<T>(T value) { return value.GetType().Name; }

    static string Text<T>(T value) { return value.ToString(); }

    static string OldNullableTypeName()
    {
        try
        {
            return TypeName<int?>(null);
        }
        catch (NullReferenceException)
        {
            return "GetType of an empty Nullable: NullReferenceException";
        }
    }

    static string OldNullUnbox()
    {
        try
        {
            object o = null;
            return UnboxPoint(o).ToString();
        }
        catch (NullReferenceException)
        {
            return "null unbox: NullReferenceException";
        }
    }

    static string OldWrongUnbox()
    {
        try
        {
            return UnboxPoint("text").ToString();
        }
        catch (InvalidCastException)
        {
            return "wrong unbox: InvalidCastException";
        }
    }

    static void Main()
    {
        Console.WriteLine(Make(1, 2).ToString());
        Console.WriteLine(Add(Make(1, 2), Make(10, 20)).ToString());
        Console.WriteLine(Moved(Make(5, 6), 3).ToString());
        Console.WriteLine(SumThroughCopy(Make(7, 8)));
        Console.WriteLine(WideTotal(MakeWide(8)));
        Console.WriteLine(DescribeTiny(MakeTiny(200, true, 'z')));
        Console.WriteLine(DescribeNamed(MakeNamed("box", 3)));

        Point a = Make(1, 1);
        Point b = Make(2, 2);
        Swap(ref a, ref b);
        Console.WriteLine(a.ToString() + " " + b.ToString());
        Reset(ref a);
        Console.WriteLine(a.ToString());

        Point[] points = new Point[3];
        ArrayStore(points, 0, Make(1, 2));
        ArrayStore(points, 2, Make(3, 4));
        ArrayMove(points, 1);
        Console.WriteLine(ArraySum(points));

        Shelf shelf = new Shelf();
        SetField(shelf, Make(9, 10));
        shelf.Label = MakeNamed("label", 4);
        Console.WriteLine(FieldOf(shelf).ToString() + " " + LabelName(shelf) + " " + LabelWhereY(shelf));

        SetStatics(5, "static");
        Console.WriteLine(StaticWide());
        Console.WriteLine(StaticNamed());

        object boxed = BoxPoint(Make(4, 5));
        Console.WriteLine(boxed.ToString() + " " + UnboxPoint(boxed).ToString() + " " + UnboxSum(boxed));
        Rect rect = new Rect();
        rect.Width = 6;
        rect.Height = 7;
        Console.WriteLine(BoxedArea(rect));

        Console.WriteLine(PairText(Pair("key", 42)));
        Console.WriteLine(DictionaryText());
        Console.WriteLine(AcrossEngines(20));
        Console.WriteLine(Churn(200));
        Console.WriteLine(TypeName<int?>(5) + " " + TypeName(Make(1, 2)) + " " + TypeName(DayOfWeek.Monday) + " " + TypeName("text"));
        Console.WriteLine("[" + Text<int?>(null) + "] [" + Text<int?>(7) + "] " + Text(Make(3, 4)) + " " + Text(DayOfWeek.Friday));
        Console.WriteLine(OldNullableTypeName());
        Console.WriteLine(OldNullUnbox());
        Console.WriteLine(OldWrongUnbox());
    }
}
