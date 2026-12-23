// IronIR with object references (docs/design/ironir.md, migration step 3): fields of every width, statics and their
// type initializers, newobj, virtual and interface calls whose receiver type changes, vectors, strings, casts, box and
// unbox.any, throw, and objects that must survive the collections --gc-stress runs before each allocation. Every method
// but Main, the constructors and those named Old* runs on IronIR (iron.ir-check).
using System;

class Shape
{
    public string Name;
    public Shape(string name) { Name = name; }
    public virtual double Area() { return 0; }
    public virtual string Kind() { return "flat"; }
    public virtual string Describe() { return Name + ":" + Kind(); }
}

class Square : Shape
{
    public double Side;
    public Square(double side) : base("square") { Side = side; }
    public override double Area() { return Side * Side; }
}

sealed class Circle : Shape
{
    public double Radius;
    public Circle(double radius) : base("circle") { Radius = radius; }
    public override double Area() { return 3 * Radius * Radius; }
    public override string Kind() { return "curved"; }
    public override string Describe() { return "round " + base.Describe(); }
}

interface ICounter
{
    int Next();
}

class Up : ICounter
{
    int value;
    public int Next() { return ++value; }
}

class Down : ICounter
{
    int value = 100;
    public int Next() { return value -= 10; }
}

class Fields
{
    public bool Flag;
    public byte B;
    public sbyte SB;
    public short S;
    public ushort US;
    public char C;
    public int I;
    public uint UI;
    public long L;
    public ulong UL;
    public float F;
    public double D;
    public object O;
    public Fields Next;
    public DayOfWeek Day;
}

class Node
{
    public int Value;
    public Node Next;
    public string Label;
}

static class Lazy
{
    public static int Value = Compute("Lazy");
    public static int Compute(string who) { Console.WriteLine("cctor " + who); return 42; }
}

class Precise
{
    public static int Value;
    static Precise() { Value = Lazy.Compute("Precise"); }
    public static int Get() { return Value + 1; }
}

class Counter
{
    public static int Created;
    public static string Last;
    public int Id;
    public Counter() { Id = ++Created; Last = "counter " + Id; }
}

class IrObjectTest
{
    static Fields Fill(Fields f)
    {
        f.Flag = true;
        f.B = 200;
        f.SB = -100;
        f.S = -30000;
        f.US = 60000;
        f.C = 'Z';
        f.I = -123456789;
        f.UI = 4000000000;
        f.L = -1234567890123L;
        f.UL = 18000000000000000000UL;
        f.F = 1.5f;
        f.D = -2.25;
        f.O = "text";
        f.Next = f;
        f.Day = DayOfWeek.Friday;
        return f;
    }

    static string Shapes(Shape[] shapes)
    {
        string text = "";

        for (int i = 0; i < shapes.Length; i++)
        {
            text += shapes[i].Describe() + "; ";
        }
        return text;
    }

    static double TotalArea(Shape[] shapes)
    {
        double total = 0;

        for (int i = 0; i < shapes.Length; i++)
        {
            total += shapes[i].Area();
        }
        return total;
    }

    static int Count(ICounter[] counters)
    {
        int sum = 0;

        for (int round = 0; round < 3; round++)
        {
            for (int i = 0; i < counters.Length; i++)
            {
                sum = sum * 3 + counters[i].Next();
            }
        }
        return sum;
    }

    static Node Build(int count, string[] labels)
    {
        Node head = null;

        for (int i = 0; i < count; i++)
        {
            Node node = new Node();
            node.Value = i;
            node.Label = labels[i % labels.Length] + "-" + labels[(i + 1) % labels.Length];
            node.Next = head;
            head = node;
        }
        return head;
    }

    static int Sum(Node head)
    {
        int sum = 0;

        for (Node node = head; node != null; node = node.Next)
        {
            sum += node.Value;
        }
        return sum;
    }

    static string LastLabel(Node head)
    {
        string last = null;

        for (Node node = head; node != null; node = node.Next)
        {
            last = node.Label;
        }
        return last;
    }

    static object[] Arrays()
    {
        int[] ints = new int[5];
        long[] longs = new long[3];
        double[] doubles = new double[2];
        byte[] bytes = new byte[4];
        short[] shorts = new short[2];
        char[] chars = new char[3];
        bool[] bools = new bool[2];
        string[] strings = new string[3];
        object[] objects = new object[11];

        for (int i = 0; i < ints.Length; i++)
        {
            ints[i] = i * i - 3;
        }
        longs[2] = long.MinValue;
        doubles[1] = 0.5;
        bytes[3] = 255;
        shorts[0] = -2;
        chars[1] = 'q';
        bools[1] = true;
        strings[0] = "a";
        strings[2] = "c";
        objects[0] = ints[4];
        objects[1] = ints[0];
        objects[2] = longs[2];
        objects[3] = doubles[1];
        objects[4] = bytes[3];
        objects[5] = shorts[0];
        objects[6] = chars[1];
        objects[7] = bools[1];
        objects[8] = strings[0] + strings[1] + strings[2];
        objects[9] = strings;
        objects[10] = ints.Length;
        return objects;
    }

    static string Casts(object o)
    {
        string s = o as string;
        Shape shape = o as Shape;
        string result = (s != null ? "string " + s : "not string") + ", " + (shape != null ? "shape " + shape.Name : "not shape");

        if (o is int)
        {
            result += ", int";
        }
        if (o is DayOfWeek)
        {
            result += ", day";
        }
        return result;
    }

    static object Box(int value) { return value; }

    static object BoxDay(DayOfWeek value) { return value; }

    static int UnboxEnumAsInt(object o) { return (int)o; }

    static DayOfWeek UnboxIntAsEnum(object o) { return (DayOfWeek)o; }

    static string CastToString(object o) { return (string)o; }

    static void Store(object[] array, int index, object value) { array[index] = value; }

    static int Load(int[] array, int index) { return array[index]; }

    static int Length(int[] array) { return array.Length; }

    static string Name(Shape shape) { return shape.Name; }

    static string Describe(Shape shape) { return shape.Describe(); }

    static void Fail(string message) { throw new InvalidOperationException(message); }

    static int[] Allocate(int length) { return new int[length]; }

    static bool SameLiteral() { return ReferenceEquals("literal", Literal()); }

    static string Literal() { return "literal"; }

    static string TypeNames(object o, Type type)
    {
        object boxedType = type;

        return type.Name + " " + boxedType.ToString() + " " + o.GetType().Name + " " + o.ToString();
    }

    static bool SameText(object o) { return o.Equals("x" + "y"); }

    static int Statics()
    {
        int value = Precise.Get() * 100 + Lazy.Value;

        for (int i = 0; i < 3; i++)
        {
            new Counter();
        }
        return value;
    }

    static void OldPrintFields(Fields f)
    {
        Console.WriteLine(f.Flag + " " + f.B + " " + f.SB + " " + f.S + " " + f.US + " " + f.C + " " + f.I + " " + f.UI + " " + f.L + " " +
                          f.UL + " " + f.F + " " + f.D + " " + f.O + " " + (f.Next == f) + " " + f.Day);
    }

    static void OldTry(string what, Func<object> action)
    {
        try
        {
            Console.WriteLine(what + ": " + action());
        }
        catch (Exception e)
        {
            Console.WriteLine(what + ": " + e.GetType().Name + ": " + e.Message);
        }
    }

    static void Main()
    {
        Shape[] shapes = { new Square(2), new Circle(1), new Shape("plain"), new Square(3) };
        Node list = Build(500, new string[] { "x", "y", "z" });

        OldPrintFields(Fill(new Fields()));
        Console.WriteLine(Shapes(shapes) + TotalArea(shapes));
        Console.WriteLine(Count(new ICounter[] { new Up(), new Down(), new Up() }));
        Console.WriteLine(Sum(list) + " " + LastLabel(list));
        Console.WriteLine(string.Join(" ", Arrays()));
        Console.WriteLine(Casts("hello"));
        Console.WriteLine(Casts(new Circle(2)));
        Console.WriteLine(Casts(Box(12)));
        Console.WriteLine(Casts(BoxDay(DayOfWeek.Monday)));
        Console.WriteLine(UnboxEnumAsInt(BoxDay(DayOfWeek.Saturday)) + " " + UnboxIntAsEnum(Box(3)));
        Console.WriteLine(SameLiteral());
        Console.WriteLine(TypeNames("xy", typeof(Shape)) + " " + SameText("xy"));
        Console.WriteLine(Statics() + " " + Counter.Created + " " + Counter.Last);
        OldTry("null field", () => Name(null));
        OldTry("null virtual", () => Describe(null));
        OldTry("index", () => Load(new int[2], 2));
        OldTry("negative index", () => Load(new int[2], -1));
        OldTry("null length", () => Length(null));
        OldTry("covariance", () => { Store(new string[1], 0, Box(5)); return "stored"; });
        OldTry("covariance null", () => { Store(new string[1], 0, null); return "stored"; });
        OldTry("cast", () => CastToString(Box(1)));
        OldTry("unbox", () => UnboxEnumAsInt("x"));
        OldTry("unbox null", () => UnboxEnumAsInt(null));
        OldTry("negative length", () => Allocate(-1));
        OldTry("throw", () => { Fail("from IronIR"); return "no"; });
    }
}
