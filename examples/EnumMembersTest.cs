using System;
using System.Collections.Generic;

// System.Enum against .NET: names, values and their order (signed values sort as unsigned), ToString with every format
// and with flags, Format, Parse and TryParse (numbers, names, lists, case, white space, overflow, errors), IsDefined,
// GetName, ToObject from every integral type, HasFlag, CompareTo, Equals, GetHashCode, GetTypeCode and IConvertible,
// for each underlying type.
class EnumMembersTest
{
    enum Color { Red, Green, Blue }
    enum Sparse : long { Low = -5, Zero = 0, High = 1L << 40, Alias = 0 }
    [Flags] enum Access : byte { None = 0, Read = 1, Write = 2, Execute = 4, ReadWrite = Read | Write, All = 7 }
    [Flags] enum Bits : ulong { A = 1, B = 2, Top = 1UL << 63 }
    [Flags] enum NoZero { One = 1, Two = 2 }
    enum Small : sbyte { Neg = -1, Pos = 1 }
    enum Wide : ushort { X = 65535, Y = 1 }
    enum Unsigned : uint { Max = 4294967295, Min = 0 }
    enum Shorty : short { M = -300, P = 300 }
    enum Empty { }

    static void Try(string name, Func<object> action)
    {
        try
        {
            object value = action();
            Console.WriteLine(name + ": " + (value == null ? "null" : value.GetType().Name + " " + value));
        }
        catch (Exception e)
        {
            Console.WriteLine(name + ": " + e.GetType().Name + ": " + e.Message);
        }
    }

    static string Join(Array array)
    {
        List<string> parts = new List<string>();
        foreach (object item in array)
        {
            parts.Add(item + "=" + Convert.ToString(Convert.ChangeType(item, Enum.GetUnderlyingType(item.GetType()))));
        }
        return string.Join(",", parts);
    }

    static void Main()
    {
        foreach (Type type in new[] { typeof(Color), typeof(Sparse), typeof(Access), typeof(Bits), typeof(NoZero), typeof(Small), typeof(Wide), typeof(Unsigned), typeof(Shorty), typeof(Empty) })
        {
            Console.WriteLine(type.Name + ": " + string.Join(",", Enum.GetNames(type)) + " | " + Join(Enum.GetValues(type)) + " | " + Enum.GetUnderlyingType(type).Name + " | " + Enum.GetValues(type).GetType().Name);
        }
        Console.WriteLine(string.Join(",", Enum.GetNames<Small>()) + " " + string.Join(",", Enum.GetValues<Shorty>()) + " " + Enum.GetValuesAsUnderlyingType(typeof(Small)).GetType().Name + " " + Enum.GetValuesAsUnderlyingType<Color>().GetValue(2));

        object[] values = { Color.Green, (Color)7, Sparse.Low, Sparse.Zero, Sparse.High, Access.ReadWrite, Access.Read | Access.Execute, (Access)8, (Access)9, Access.None, Bits.A | Bits.Top, (Bits)4, (NoZero)0, NoZero.One | NoZero.Two, Small.Neg, (Small)(-128), Wide.X, Unsigned.Max, Shorty.M };
        foreach (object value in values)
        {
            Enum e = (Enum)value;
            Console.WriteLine(e.ToString() + " | G=" + e.ToString("G") + " D=" + e.ToString("d") + " X=" + e.ToString("X") + " x=" + e.ToString("x") + " F=" + e.ToString("F") + " | " + e.GetTypeCode() + " " + e.GetHashCode() + " " +
                              Enum.IsDefined(value.GetType(), value) + " [" + Enum.GetName(value.GetType(), value) + "] " + Enum.Format(value.GetType(), value, "D") + " " + $"{value:G}");
        }
        Try("format bad", () => Color.Red.ToString("Q"));
        Try("format long", () => Color.Red.ToString("GG"));
        Console.WriteLine(Color.Blue.ToString("") + " " + Color.Blue.ToString((string)null));

        string[] inputs = { "Green", "green", " Blue ", "1", "-1", "7", "Red, Blue", "Red,", "Purple", "", "  ", "+2", "0x1", "2147483648", "Read, Write", "Write,Execute", "9", "Read | Write", "5Read" };
        foreach (string input in inputs)
        {
            Try("Parse Color '" + input + "'", () => Enum.Parse(typeof(Color), input));
        }
        Try("Parse ignoreCase", () => Enum.Parse(typeof(Color), "BLUE", true));
        Try("Parse flags", () => Enum.Parse(typeof(Access), "Read, Write, Execute"));
        Try("Parse byte overflow", () => Enum.Parse(typeof(Access), "256"));
        Try("Parse sbyte overflow", () => Enum.Parse(typeof(Small), "-129"));
        Try("Parse ulong", () => Enum.Parse(typeof(Bits), "18446744073709551615"));
        Try("Parse uint negative", () => Enum.Parse(typeof(Unsigned), "-1"));
        Try("Parse long negative", () => Enum.Parse(typeof(Sparse), "-5"));
        Try("Parse null", () => Enum.Parse(typeof(Color), null));
        Try("Parse not enum", () => Enum.Parse(typeof(int), "1"));
        Try("Parse generic", () => Enum.Parse<Shorty>("P"));
        Color parsed;
        Console.WriteLine(Enum.TryParse("Blue", out parsed) + " " + parsed + " " + Enum.TryParse("blue", out parsed) + " " + parsed + " " + Enum.TryParse("blue", true, out parsed) + " " + parsed + " " +
                          Enum.TryParse("nope", out parsed) + " " + parsed + " " + Enum.TryParse((string)null, out parsed) + " " + Enum.TryParse("99999999999", out parsed));
        object boxed;
        Console.WriteLine(Enum.TryParse(typeof(Access), "Read,Write", out boxed) + " " + boxed + " " + Enum.TryParse(typeof(Access), "x", true, out boxed) + " " + (boxed == null));
        Try("TryParse not enum", () => Enum.TryParse<int>("1", out _) ? "yes" : "no");

        Try("IsDefined string", () => Enum.IsDefined(typeof(Color), "Red"));
        Try("IsDefined int", () => Enum.IsDefined(typeof(Color), 1));
        Try("IsDefined long for int", () => Enum.IsDefined(typeof(Color), 1L));
        Try("IsDefined other enum", () => Enum.IsDefined(typeof(Color), Access.Read));
        Try("IsDefined double", () => Enum.IsDefined(typeof(Color), 1.0));
        Try("IsDefined generic", () => Enum.IsDefined(Shorty.M));
        Try("GetName long", () => Enum.GetName(typeof(Color), 2L));
        Try("GetName out of range", () => Enum.GetName(typeof(Small), 200));
        Try("GetName string", () => Enum.GetName(typeof(Color), "Red"));
        Try("GetName generic", () => Enum.GetName(Wide.Y));
        Try("GetNames not enum", () => Enum.GetNames(typeof(string)));
        Try("GetValues null", () => Enum.GetValues(null));

        Try("ToObject int", () => Enum.ToObject(typeof(Color), 2));
        Try("ToObject long trunc", () => Enum.ToObject(typeof(Access), 258L));
        Try("ToObject ulong", () => Enum.ToObject(typeof(Bits), ulong.MaxValue));
        Try("ToObject sbyte", () => Enum.ToObject(typeof(Unsigned), (sbyte)-1));
        Try("ToObject object short", () => Enum.ToObject(typeof(Shorty), (object)(short)-300));
        Try("ToObject object bool", () => Enum.ToObject(typeof(Color), (object)true));
        Try("ToObject object enum", () => Enum.ToObject(typeof(Color), (object)Access.Write));
        Try("ToObject object string", () => Enum.ToObject(typeof(Color), (object)"1"));
        Try("ToObject not enum", () => Enum.ToObject(typeof(int), 1));

        Console.WriteLine((Access.ReadWrite).HasFlag(Access.Read) + " " + Access.Read.HasFlag(Access.ReadWrite) + " " + Access.All.HasFlag(Access.None) + " " + (Bits.A | Bits.Top).HasFlag(Bits.Top));
        Try("HasFlag other", () => Access.Read.HasFlag(Color.Red));
        Try("HasFlag null", () => Access.Read.HasFlag(null));
        Console.WriteLine(Small.Neg.CompareTo(Small.Pos) + " " + Unsigned.Max.CompareTo(Unsigned.Min) + " " + Sparse.Low.CompareTo(Sparse.High) + " " + Color.Red.CompareTo(null) + " " + Color.Red.Equals(Color.Red) + " " +
                          Color.Red.Equals(0) + " " + Color.Red.Equals(Access.None) + " " + Sparse.Zero.Equals(Sparse.Alias));
        Try("CompareTo other", () => Color.Red.CompareTo(Access.None));
        Try("Format underlying", () => Enum.Format(typeof(Access), (byte)3, "G"));
        Try("Format wrong underlying", () => Enum.Format(typeof(Access), 3, "G"));
        Try("Format other enum", () => Enum.Format(typeof(Access), Color.Red, "G"));
        Try("Format empty", () => Enum.Format(typeof(Access), Access.Read, ""));
        Try("Format x", () => Enum.Format(typeof(Shorty), (short)-300, "x"));

        Console.WriteLine(Convert.ToInt32(Color.Blue) + " " + Convert.ToString(Access.ReadWrite) + " " + Convert.ToDouble(Small.Neg) + " " + Convert.ChangeType(Shorty.M, typeof(long)) + " " + ((IConvertible)Wide.X).ToInt64(null) + " " +
                          Convert.GetTypeCode(Unsigned.Max) + " " + Convert.ToDecimal(Sparse.High));
        Try("Convert to DateTime", () => ((IConvertible)Color.Red).ToDateTime(null));
        Try("Convert overflow", () => Convert.ToByte(Shorty.P));
        Dictionary<Color, int> map = new Dictionary<Color, int> { { Color.Red, 1 }, { Color.Blue, 3 } };
        Console.WriteLine(map[Color.Blue] + " " + map.ContainsKey(Color.Green) + " " + new HashSet<Access> { Access.Read, Access.Read, Access.Write }.Count);
        List<Small> sorted = new List<Small> { Small.Pos, Small.Neg };
        sorted.Sort();
        Console.WriteLine(string.Join(",", sorted) + " " + Comparer<Small>.Default.Compare(Small.Neg, Small.Pos));
    }
}
