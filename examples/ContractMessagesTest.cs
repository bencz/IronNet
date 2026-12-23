using System;
using System.Collections.Generic;
using System.Globalization;
using System.Text;

// Messages, indexes and checks that follow .NET exactly: Latin-1's best-fit fallback (also across encoder calls), the
// "buffer too small" messages with code page and fallback names, DecoderFallbackException.Index (relative to the call,
// negative for bytes held from earlier decoder calls), null checks before style checks in Parse, the capacity
// messages of Dictionary and StringBuilder, CompareInfo option errors, Type.IsSubclassOf(null) and the
// collection-modified messages of each collection.
class ContractMessagesTest
{
    static void Show(Action a)
    {
        try
        {
            a();
            Console.WriteLine("no exception");
        }
        catch (Exception e)
        {
            Console.WriteLine(e.GetType().Name + ": " + e.Message + (e is ArgumentException ae ? " [" + ae.ParamName + "]" : ""));
        }
    }

    static void Main()
    {
        Encoding latin = Encoding.GetEncoding("iso-8859-1");
        Console.WriteLine(latin.GetString(latin.GetBytes("ĀāŁ€😀\uD800x\uDC00")));
        Encoder enc = latin.GetEncoder();
        char[] hi = { '\uD83D' }; char[] lo = { '\uDE00' }; byte[] buf = new byte[10];
        Console.WriteLine(enc.GetBytes(hi, 0, 1, buf, 0, false) + " " + enc.GetBytes(lo, 0, 1, buf, 0, false));
        Show(() => latin.GetBytes("Āab".ToCharArray(), 0, 3, new byte[1], 0));
        Show(() => Encoding.UTF8.GetBytes("abc".ToCharArray(), 0, 3, new byte[1], 0));
        Show(() => new UTF8Encoding(false, true).GetBytes("abc".ToCharArray(), 0, 3, new byte[1], 0));
        Show(() => Encoding.UTF8.GetChars(new byte[] { 0x41, 0x42 }, 0, 2, new char[1], 0));
        Show(() => new UTF8Encoding(false, true).GetString(new byte[] { 0x41, 0xE2, 0x82 }));
        Show(() => new UTF8Encoding(false, true).GetDecoder().GetChars(new byte[] { 0x41, 0xE2, 0x82 }, 0, 3, new char[5], 0, true));
        Show(() => new UnicodeEncoding(false, false, true).GetString(new byte[] { 0x41, 0x00, 0x00, 0xD8, 0x42, 0x00 }));
        try { new UTF8Encoding(false, true).GetString(new byte[] { 0x41, 0xE2, 0x82 }); } catch (DecoderFallbackException e) { Console.WriteLine(e.Index + " " + BitConverterHex(e.BytesUnknown)); }
        try { new UTF8Encoding(false, true).GetDecoder().GetChars(new byte[] { 0x41, 0xE2, 0x82 }, 0, 3, new char[5], 0, true); } catch (DecoderFallbackException e) { Console.WriteLine(e.Index + " " + BitConverterHex(e.BytesUnknown)); }
        try
        {
            Decoder d = new UTF8Encoding(false, true).GetDecoder();
            d.GetChars(new byte[] { 0x41, 0xE2 }, 0, 2, new char[5], 0, false);
            d.GetChars(new byte[] { 0x82 }, 0, 1, new char[5], 0, true);
        }
        catch (DecoderFallbackException e)
        {
            Console.WriteLine(e.Index + " " + BitConverterHex(e.BytesUnknown));
        }
        try { new UnicodeEncoding(false, false, true).GetString(new byte[] { 0x41, 0x00, 0x00, 0xD8, 0x42, 0x00 }); } catch (DecoderFallbackException e) { Console.WriteLine(e.Index + " " + BitConverterHex(e.BytesUnknown)); }
        try { new UnicodeEncoding(false, false, true).GetString(new byte[] { 0x41, 0x00, 0x00, 0xD8 }); } catch (DecoderFallbackException e) { Console.WriteLine(e.Index + " " + BitConverterHex(e.BytesUnknown)); }
        try { new UTF32Encoding(false, false, true).GetString(new byte[] { 0x41, 0, 0, 0, 0, 0xD8, 0, 0 }); } catch (DecoderFallbackException e) { Console.WriteLine(e.Index + " " + BitConverterHex(e.BytesUnknown)); }
        Show(() => double.Parse(null, NumberStyles.HexNumber));
        Show(() => float.Parse(null, NumberStyles.HexNumber));
        Show(() => int.Parse(null, (NumberStyles)0x7FFF));
        Show(() => new Dictionary<int, int>(-1));
        Show(() => new StringBuilder(5, 10).Append("01234567890"));
        Show(() => new StringBuilder(5, 10).Append('x', 11));
        Show(() => new StringBuilder(5, 10).Insert(0, "01234567890"));
        Show(() => CultureInfo.InvariantCulture.CompareInfo.IsPrefix("a", "a", CompareOptions.Ordinal | CompareOptions.IgnoreCase));
        Show(() => CultureInfo.InvariantCulture.CompareInfo.GetHashCode("a", CompareOptions.Ordinal | CompareOptions.IgnoreCase));
        Show(() => CultureInfo.InvariantCulture.CompareInfo.IsSuffix("a", "a", CompareOptions.Ordinal | CompareOptions.IgnoreCase));
        Show(() => CultureInfo.InvariantCulture.CompareInfo.IndexOf("a", "a", CompareOptions.Ordinal | CompareOptions.IgnoreCase));
        Show(() => CultureInfo.InvariantCulture.CompareInfo.Compare("a", "a", CompareOptions.Ordinal | CompareOptions.IgnoreCase));
        Show(() => typeof(string).IsSubclassOf(null));
        var l = new List<int> { 1 }; Show(() => { foreach (var x in l) l.Add(2); });
        var q = new Queue<int>(); q.Enqueue(1); Show(() => { foreach (var x in q) q.Enqueue(2); });
        var st = new Stack<int>(); st.Push(1); Show(() => { foreach (var x in st) st.Push(2); });
        var hs = new HashSet<int> { 1 }; Show(() => { foreach (var x in hs) hs.Add(2); });
    }

    static string BitConverterHex(byte[] b)
    {
        StringBuilder sb = new StringBuilder();
        foreach (byte x in b)
        {
            sb.Append(x.ToString("X2"));
        }
        return sb.ToString();
    }
}
