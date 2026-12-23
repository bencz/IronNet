using System;
using System.Globalization;

// The shortest round-trip text of doubles and floats against .NET: random bit patterns of every exponent, values next
// to powers of two (where the rounding interval is asymmetric) and powers of ten, subnormals, the limits, and the
// fixed-point formats around powers of ten. Each group prints a few samples and a hash of every string it produced.
class FloatingShortestTest
{
    static ulong s_state = 0x9E3779B97F4A7C15UL;

    static ulong Next()
    {
        s_state ^= s_state << 13;
        s_state ^= s_state >> 7;
        s_state ^= s_state << 17;
        return s_state;
    }

    static ulong s_hash;
    static int s_count;

    static void Add(string text)
    {
        foreach (char c in text)
        {
            s_hash = (s_hash ^ c) * 1099511628211UL;
        }
        s_hash = (s_hash ^ '|') * 1099511628211UL;
        s_count++;
    }

    static void Group(string name)
    {
        Console.WriteLine(name + ": " + s_count + " strings, hash " + s_hash.ToString("X16"));
        s_hash = 14695981039346656037UL;
        s_count = 0;
    }

    static void Main()
    {
        CultureInfo ci = CultureInfo.InvariantCulture;
        s_hash = 14695981039346656037UL;

        for (int i = 0; i < 4000; i++)
        {
            double d = BitConverter.Int64BitsToDouble((long)Next());
            string text = d.ToString("R", ci);
            Add(text);
            Add(d.ToString(ci));
            if (i < 6)
            {
                Console.WriteLine("random double " + text);
            }
        }
        Group("random doubles");

        for (int i = 0; i < 4000; i++)
        {
            float f = BitConverter.Int32BitsToSingle((int)Next());
            string text = f.ToString(ci);
            Add(text);
            Add(f.ToString("R", ci));
            if (i < 6)
            {
                Console.WriteLine("random float " + text);
            }
        }
        Group("random floats");

        for (int e = -1074; e <= 1023; e++)
        {
            double p = Math.Pow(2, e);
            Add(p.ToString(ci));
            Add(BitConverter.Int64BitsToDouble(BitConverter.DoubleToInt64Bits(p) - 1).ToString(ci));
            Add(BitConverter.Int64BitsToDouble(BitConverter.DoubleToInt64Bits(p) + 1).ToString(ci));
        }
        Console.WriteLine("2^-1022 neighbours: " + BitConverter.Int64BitsToDouble(0x0010000000000000L - 1).ToString(ci) + " " +
                          BitConverter.Int64BitsToDouble(0x0010000000000000L).ToString(ci) + " " + BitConverter.Int64BitsToDouble(0x0010000000000001L).ToString(ci));
        Group("doubles next to powers of two");

        for (int e = -149; e <= 127; e++)
        {
            float p = (float)Math.Pow(2, e);
            Add(p.ToString(ci));
            Add(BitConverter.Int32BitsToSingle(BitConverter.SingleToInt32Bits(p) - 1).ToString(ci));
            Add(BitConverter.Int32BitsToSingle(BitConverter.SingleToInt32Bits(p) + 1).ToString(ci));
        }
        Group("floats next to powers of two");

        for (int e = -323; e <= 308; e++)
        {
            double p = double.Parse("1e" + e, ci);
            Add(p.ToString(ci));
            Add(BitConverter.Int64BitsToDouble(BitConverter.DoubleToInt64Bits(p) - 1).ToString(ci));
            Add(BitConverter.Int64BitsToDouble(BitConverter.DoubleToInt64Bits(p) + 1).ToString(ci));
            Add(p.ToString("F2", ci));
            Add((p * 0.9999999999999999).ToString("F3", ci));
            Add(p.ToString("N1", ci));
        }
        Console.WriteLine("powers of ten: " + (1e23).ToString(ci) + " " + (9.999999999999999e22).ToString(ci) + " " + (1e-5).ToString(ci) + " " + 100.0.ToString("F2", ci) +
                          " " + 0.995.ToString("F2", ci) + " " + 9.995.ToString("F2", ci) + " " + 999.9999999999999.ToString("F2", ci) + " " + 0.0005.ToString("F3", ci));
        Group("doubles around powers of ten");

        double[] limits = { double.Epsilon, double.MaxValue, double.MinValue, 1.0 / 3, 2.0 / 3, 0.1, 0.2, 0.3, 0.1 + 0.2, 123456789012345680, 5e-324, 1.7976931348623157e308, 4.9406564584124654e-324 };
        foreach (double d in limits)
        {
            Console.WriteLine("limit " + d.ToString(ci) + " " + d.ToString("E16", ci) + " " + d.ToString("F4", ci).Length);
        }
        float[] floatLimits = { float.Epsilon, float.MaxValue, float.MinValue, 1f / 3, 0.1f, 16777216f, 16777217f, 3.4028235e38f, 1.17549435e-38f };
        foreach (float f in floatLimits)
        {
            Console.WriteLine("float limit " + f.ToString(ci) + " " + f.ToString("E9", ci));
        }
    }
}
