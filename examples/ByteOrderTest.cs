using System;
using System.Text;
using System.Threading;

// Results that must not depend on the host's byte order (the expected output is the same on little- and big-endian
// .NET): the byte layout of the UTF-16 and UTF-32 encodings and their preambles, same-size reinterpretations of
// floating-point bits, Interlocked on double and float, array copies that reinterpret elements, and string hashing of
// equal strings.
class ByteOrderTest
{
    static string Hex(byte[] bytes)
    {
        StringBuilder text = new StringBuilder();
        foreach (byte b in bytes)
        {
            text.Append(b.ToString("X2"));
        }
        return text.ToString();
    }

    static unsafe void Main()
    {
        string sample = "Aé€\U0001F600";
        Console.WriteLine(Hex(new UnicodeEncoding(false, true).GetPreamble()) + " " + Hex(new UnicodeEncoding(true, true).GetPreamble()));
        Console.WriteLine(Hex(Encoding.Unicode.GetBytes(sample)) + " " + Hex(Encoding.BigEndianUnicode.GetBytes(sample)));
        Console.WriteLine(Hex(new UTF32Encoding(false, true).GetPreamble()) + " " + Hex(new UTF32Encoding(true, true).GetPreamble()));
        Console.WriteLine(Hex(new UTF32Encoding(false, false).GetBytes(sample)) + " " + Hex(new UTF32Encoding(true, false).GetBytes(sample)));
        Console.WriteLine(Encoding.BigEndianUnicode.GetString(Encoding.BigEndianUnicode.GetBytes(sample)) == sample);
        Console.WriteLine(new UTF32Encoding(true, false).GetString(new UTF32Encoding(true, false).GetBytes(sample)) == sample);

        float single = -1.5f;
        double number = 6.02214076e23;
        Console.WriteLine((*(uint*)&single).ToString("X8") + " " + (*(ulong*)&number).ToString("X16"));
        uint bits = 0x40490FDB;
        Console.WriteLine((*(float*)&bits).ToString("R"));

        double target = 1.25;
        Console.WriteLine(Interlocked.Exchange(ref target, 2.5) + " " + Interlocked.CompareExchange(ref target, 3.75, 2.5) + " " + target);
        float targetSingle = 1.5f;
        Console.WriteLine(Interlocked.Exchange(ref targetSingle, 0.25f) + " " + targetSingle);

        uint[] unsigned = new uint[2];
        Array.Copy(new[] { -1, 0x01020304 }, unsigned, 2);
        long[] widened = new long[2];
        Array.Copy(new short[] { -2, 0x0102 }, widened, 2);
        Console.WriteLine(unsigned[0].ToString("X") + " " + unsigned[1].ToString("X") + " " + widened[0] + " " + widened[1]);

        Console.WriteLine("byte order".GetHashCode() == string.Concat("byte ", "order").GetHashCode());
    }
}
