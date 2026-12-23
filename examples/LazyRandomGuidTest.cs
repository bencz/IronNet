using System;
using System.Collections.Generic;
using System.Text;
using System.Threading;

// Lazy<T>, Random and Guid against .NET. Lazy: each thread-safety mode, value factories, the default constructor, cached
// and uncached exceptions, recursion, ToString. Random: the sequences a seed produces (they are fixed by .NET's
// compatible algorithm), argument checks, derived types that override Sample, and range checks for unseeded
// instances. Guid: parsing every format with the compatibility forms and errors, formatting, the byte layout,
// comparison and NewGuid's version and variant bits.
class LazyRandomGuidTest
{
    class Widget
    {
        public static int Created;
        public Widget() { Created++; }
        public override string ToString() => "Widget#" + Created;
    }

    class Throwing
    {
        public Throwing() { throw new InvalidOperationException("ctor failed"); }
    }

    class NoDefault
    {
        public NoDefault(int x) { }
    }

    struct Point
    {
        public int X;
        public Point(int x) { X = x; }
    }

    class HalfRandom : Random
    {
        public HalfRandom(int seed) : base(seed) { }
        protected override double Sample() => base.Sample() / 2;
    }

    static void Try(string name, Func<object> action)
    {
        try
        {
            object value = action();
            Console.WriteLine(name + ": " + (value == null ? "null" : value.ToString()));
        }
        catch (Exception e)
        {
            Console.WriteLine(name + ": " + e.GetType().Name + ": " + e.Message + (e.InnerException == null ? "" : " / " + e.InnerException.GetType().Name + ": " + e.InnerException.Message));
        }
    }

    static void Main()
    {
        Lazy<Widget> lazy = new Lazy<Widget>();
        Console.WriteLine(lazy.IsValueCreated + " " + lazy + " " + Widget.Created);
        Console.WriteLine(lazy.Value + " " + lazy.IsValueCreated + " " + ReferenceEquals(lazy.Value, lazy.Value) + " " + Widget.Created);
        int calls = 0;
        foreach (LazyThreadSafetyMode mode in new[] { LazyThreadSafetyMode.None, LazyThreadSafetyMode.PublicationOnly, LazyThreadSafetyMode.ExecutionAndPublication })
        {
            Lazy<string> text = new Lazy<string>(() => { calls++; return "made" + calls; }, mode);
            Console.WriteLine(mode + ": " + text.Value + " " + text.Value + " " + text.IsValueCreated);
            int failures = 0;
            Lazy<int> failing = new Lazy<int>(() => { failures++; throw new ArgumentException("factory " + failures); }, mode);
            Try("  first", () => failing.Value);
            Try("  second", () => failing.Value);
            Console.WriteLine("  created " + failing.IsValueCreated + " " + failures);
        }
        Try("default ctor throws", () => new Lazy<Throwing>().Value);
        Try("no default ctor", () => new Lazy<NoDefault>().Value);
        Try("struct", () => new Lazy<Point>().Value.X);
        Try("string", () => new Lazy<string>().Value);
        Try("interface", () => new Lazy<IDisposable>().Value);
        Lazy<int> recursive = null;
        recursive = new Lazy<int>(() => recursive.Value);
        Try("recursive", () => recursive.Value);
        Try("bad mode", () => new Lazy<int>(() => 1, (LazyThreadSafetyMode)7));
        Try("null factory", () => new Lazy<int>((Func<int>)null));
        Console.WriteLine(new Lazy<int>(() => 7, true).Value + " " + new Lazy<int>(false).Value + " " + new Lazy<int>(9).Value + " " + new Lazy<int>(9).IsValueCreated);
        Lazy<string, int> withMetadata = new Lazy<string, int>(() => "v", 42);
        Console.WriteLine(withMetadata.Metadata + " " + withMetadata.Value);
        Try("value ToString null", () => new Lazy<string>(() => null).ToString());

        foreach (int seed in new[] { 0, 42, -1, int.MinValue, int.MaxValue })
        {
            Random random = new Random(seed);
            StringBuilder line = new StringBuilder("seed " + seed + ":");
            for (int i = 0; i < 3; i++) line.Append(' ').Append(random.Next());
            line.Append(" |");
            for (int i = 0; i < 3; i++) line.Append(' ').Append(random.Next(100));
            line.Append(" |");
            for (int i = 0; i < 3; i++) line.Append(' ').Append(random.Next(-50, 50));
            line.Append(" | ").Append(random.Next(int.MinValue, int.MaxValue)).Append(' ').Append(random.NextDouble().ToString("R"));
            byte[] bytes = new byte[5];
            random.NextBytes(bytes);
            line.Append(" | ").Append(BitConverter.ToString(bytes)).Append(" | ").Append(random.NextInt64()).Append(' ').Append(random.NextInt64(1000)).Append(' ').Append(random.NextInt64(-5, 5)).Append(' ').Append(random.NextSingle().ToString("R"));
            Console.WriteLine(line);
        }
        HalfRandom half = new HalfRandom(7);
        Console.WriteLine("derived: " + half.Next(1000) + " " + half.NextDouble().ToString("R") + " " + half.Next() + " " + half.Next(10, 20) + " " + half.NextInt64(100));
        Try("negative max", () => new Random(1).Next(-1));
        Try("swapped", () => new Random(1).Next(5, 1));
        Try("null bytes", () => { new Random(1).NextBytes(null); return "x"; });
        Random unseeded = new Random();
        bool inRange = true;
        for (int i = 0; i < 200; i++)
        {
            int n = unseeded.Next(10, 20);
            double d = unseeded.NextDouble();
            long l = unseeded.NextInt64(-3, 3);
            inRange &= n >= 10 && n < 20 && d >= 0 && d < 1 && l >= -3 && l < 3 && unseeded.Next(1) == 0 && unseeded.Next(5, 5) == 5;
        }
        Console.WriteLine("unseeded in range: " + inRange);

        Guid guid = new Guid("d85b1407-351d-4694-9392-03acc5870eb1");
        foreach (string f in new[] { "", "D", "N", "B", "P", "X", "d", "x" })
        {
            Console.WriteLine("format " + f + ": " + guid.ToString(f));
        }
        Console.WriteLine(guid + " " + Guid.Empty + " " + BitConverter.ToString(guid.ToByteArray()) + " " + new Guid(guid.ToByteArray()).Equals(guid));
        Console.WriteLine(new Guid(1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11) + " " + new Guid(0xFFFFFFFF, 0xFFFF, 0, 0xFF, 0, 0, 0, 0, 0, 0, 1) + " " + new Guid(-1, -2, -3, new byte[] { 1, 2, 3, 4, 5, 6, 7, 8 }));
        string[] inputs =
        {
            "d85b1407351d4694939203acc5870eb1", " {d85b1407-351d-4694-9392-03acc5870eb1} ", "(D85B1407-351D-4694-9392-03ACC5870EB1)",
            "{0xd85b1407,0x351d,0x4694,{0x93,0x92,0x03,0xac,0xc5,0x87,0x0e,0xb1}}", "{ 0xd85b1407 , 0x351d,0x4694, {0x93,0x92,0x3,0xac,0xc5,0x87,0xe,0xb1}}",
            "+0x5b1407-+0x1d-0X94-9392-03acc5870eb1", "d85b1407-351d-4694-9392-03acc5870eb", "d85b1407-351d-4694-9392_03acc5870eb1", "d85b1407-351d-4694-9392-03acc5870ebz",
            "{d85b1407-351d-4694-9392-03acc5870eb1)", "{0xd85b1407,0x351d,0x4694,{0x93,0x92,0x03,0xac,0xc5,0x87,0x0e,0x1b1}}",
            "{0x1d85b14070,0x351d,0x4694,{0x93,0x92,0x03,0xac,0xc5,0x87,0x0e,0xb1}}", "{0xd85b1407,0x351d,0x4694,{0x93,0x92,0x03,0xac,0xc5,0x87,0x0e,0xb1}}x",
            "{0xd85b1407,351d,0x4694,{0x93,0x92,0x03,0xac,0xc5,0x87,0x0e,0xb1}}", "{0xd85b1407,0x351d,0x4694,0x93,0x92,0x03,0xac,0xc5,0x87,0x0e,0xb1}}", "short",
        };
        foreach (string input in inputs)
        {
            Try("Parse " + input, () => Guid.Parse(input));
            Try("  ctor", () => new Guid(input));
            Guid parsed;
            Console.WriteLine("  TryParse " + Guid.TryParse(input, out parsed) + " " + parsed);
        }
        Try("ParseExact N", () => Guid.ParseExact("d85b1407351d4694939203acc5870eb1", "N"));
        Try("ParseExact N wrong", () => Guid.ParseExact("d85b1407-351d-4694-9392-03acc5870eb1", "N"));
        Try("ParseExact bad format", () => Guid.ParseExact("d85b1407351d4694939203acc5870eb1", "Q"));
        Try("ParseExact long format", () => Guid.ParseExact("d85b1407351d4694939203acc5870eb1", "NN"));
        Guid exact;
        Console.WriteLine(Guid.TryParseExact("(d85b1407-351d-4694-9392-03acc5870eb1)", "P", out exact) + " " + exact + " " + Guid.TryParseExact("(d85b1407-351d-4694-9392-03acc5870eb1)", "B", out exact) + " " + Guid.TryParseExact(null, "D", out exact));
        Try("Parse null", () => Guid.Parse((string)null));
        Try("bad bytes", () => new Guid(new byte[15]));
        Try("bad d", () => new Guid(1, 2, 3, new byte[7]));
        Try("format bad", () => guid.ToString("Z"));
        Guid small = new Guid("00000000-0000-0000-0000-000000000001");
        Guid big = new Guid("80000000-0000-0000-0000-000000000000");
        Console.WriteLine(small.CompareTo(big) + " " + big.CompareTo(small) + " " + small.CompareTo(small) + " " + small.CompareTo(null) + " " + (small < big) + " " + (small == new Guid(small.ToString())) + " " + (small != big) + " " +
                          (guid.GetHashCode() == new Guid(guid.ToString()).GetHashCode()) + " " + guid.Equals((object)guid) + " " + guid.Equals("x"));
        Try("compare string", () => guid.CompareTo("x"));
        List<Guid> sorted = new List<Guid> { big, small, Guid.Empty };
        sorted.Sort();
        Console.WriteLine(string.Join(",", sorted));
        Guid fresh = Guid.NewGuid();
        string freshText = fresh.ToString();
        Console.WriteLine(freshText.Length + " " + freshText[14] + " " + ("89ab".IndexOf(freshText[19]) >= 0) + " " + (fresh != Guid.NewGuid()) + " " + (fresh != Guid.Empty));
    }
}
