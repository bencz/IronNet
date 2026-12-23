using System;
using System.Text;

// The built-in encodings against .NET: identity (code pages, names, preambles, maximum counts), encoding of lone
// surrogates, decoding of invalid and truncated sequences, the throwing variants, and a decoder that keeps an
// incomplete sequence between calls.
class EncodingContractTest
{
    static string Hex(byte[] bytes)
    {
        StringBuilder text = new StringBuilder();
        for (int i = 0; i < bytes.Length; i++)
        {
            text.Append(i == 0 ? "" : "-").Append(bytes[i].ToString("X2"));
        }
        return text.ToString();
    }

    static string Units(string s)
    {
        StringBuilder text = new StringBuilder();
        for (int i = 0; i < s.Length; i++)
        {
            text.Append(i == 0 ? "" : ",").Append(((int)s[i]).ToString("X"));
        }
        return text.ToString();
    }

    static void Main()
    {
        Encoding[] encodings =
        {
            Encoding.UTF8, Encoding.ASCII, Encoding.Unicode, Encoding.BigEndianUnicode, Encoding.UTF32, Encoding.Default,
            Encoding.Latin1, new UTF8Encoding(false), new UnicodeEncoding(true, true), new UTF32Encoding(true, false)
        };
        byte[] invalid = { 0x41, 0xE2, 0x82, 0x41, 0xF0, 0x9F, 0x98, 0xC3 };
        foreach (Encoding e in encodings)
        {
            Console.WriteLine("cp=" + e.CodePage + " web=" + e.WebName + " name=" + e.EncodingName + " header=" + e.HeaderName + " body=" + e.BodyName +
                              " win=" + e.WindowsCodePage + " single=" + e.IsSingleByte + " ro=" + e.IsReadOnly + " pre=" + Hex(e.GetPreamble()) +
                              " max=" + e.GetMaxByteCount(10) + "/" + e.GetMaxCharCount(10));
            Console.WriteLine("  enc " + Hex(e.GetBytes("Aé€\U0001F600\uD800x")));
            Console.WriteLine("  dec " + Units(e.GetString(invalid)));
            Console.WriteLine("  counts " + e.GetByteCount("héllo") + " " + e.GetCharCount(invalid));
        }

        Console.WriteLine(Encoding.UTF8.GetString(new byte[] { 0xE2, 0x82 }).Length + " " + Encoding.UTF8.GetString(new byte[] { 0xF0, 0x9F, 0x98 }).Length + " " +
                          Encoding.UTF8.GetString(new byte[] { 0xED, 0xA0, 0x80 }).Length + " " + Encoding.UTF8.GetString(new byte[] { 0xC0, 0x80 }).Length + " " +
                          Encoding.UTF8.GetString(new byte[] { 0xF4, 0x90, 0x80, 0x80 }).Length);
        Console.WriteLine(Encoding.UTF8.Equals(new UTF8Encoding(true)) + " " + Encoding.UTF8.Equals(new UTF8Encoding(false)) + " " +
                          Encoding.GetEncoding("utf-8").Equals(Encoding.UTF8) + " " + Encoding.GetEncoding(1200).WebName + " " +
                          Encoding.GetEncoding("latin1").WebName + " " + (Encoding.UTF8.GetHashCode() == new UTF8Encoding(true).GetHashCode()));

        try
        {
            Encoding.GetEncoding(1252);
        }
        catch (Exception ex)
        {
            Console.WriteLine(ex.GetType() + ": " + ex.Message);
        }

        try
        {
            Encoding.GetEncoding("foo");
        }
        catch (Exception ex)
        {
            Console.WriteLine(ex.GetType() + ": " + ex.Message);
        }

        try
        {
            new UTF8Encoding(false, true).GetString(new byte[] { 0xC3 });
        }
        catch (Exception ex)
        {
            Console.WriteLine(ex.GetType() + ": " + ex.Message);
        }

        try
        {
            new UTF8Encoding(false, true).GetBytes("\uD800");
        }
        catch (Exception ex)
        {
            Console.WriteLine(ex.GetType() + ": " + ex.Message);
        }

        try
        {
            Encoding.UTF8.GetBytes("abc", 1, 5, new byte[10], 0);
        }
        catch (Exception ex)
        {
            Console.WriteLine(ex.GetType() + ": " + ex.Message);
        }

        Decoder decoder = Encoding.UTF8.GetDecoder();
        char[] chars = new char[10];
        int first = decoder.GetChars(new byte[] { 0x41, 0xE2, 0x82 }, 0, 3, chars, 0);
        int second = decoder.GetChars(new byte[] { 0xAC, 0x42 }, 0, 2, chars, first);
        Console.WriteLine(first + " " + second + " " + Units(new string(chars, 0, first + second)));

        Encoder encoder = Encoding.UTF8.GetEncoder();
        byte[] bytes = new byte[10];
        int written = encoder.GetBytes(new[] { 'a', '\uD83D' }, 0, 2, bytes, 0, false);
        written += encoder.GetBytes(new[] { '\uDE00' }, 0, 1, bytes, written, true);
        byte[] result = new byte[written];
        Array.Copy(bytes, result, written);
        Console.WriteLine(Hex(result));
        Console.WriteLine(Hex(Encoding.Convert(Encoding.Unicode, Encoding.UTF8, Encoding.Unicode.GetBytes("été"))));
    }
}
