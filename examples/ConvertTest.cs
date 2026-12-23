using System;
using System.Globalization;
using System.Text;

// System.Convert, IConvertible, TypeCode, DBNull and BitConverter against .NET: every ToXxx family over the primitive
// sources (rounding of floating-point and decimal values to integers, overflow, strings with providers, null), bases
// 2, 8, 10 and 16, ChangeType by Type and TypeCode, Base64 with and without line breaks and its decoding rules, and the
// byte-array conversions of BitConverter in the host's byte order (printed only through round trips and for
// IsLittleEndian-dependent layouts, so the output is the same on both byte orders).
class ConvertTest
{
    static void Try(string name, Func<object> action)
    {
        try
        {
            object value = action();
            Console.WriteLine(name + ": " + (value == null ? "null" : value.GetType().Name + " " + Show(value)));
        }
        catch (Exception e)
        {
            Console.WriteLine(name + ": " + e.GetType().Name + ": " + e.Message);
        }
    }

    static string Show(object value)
    {
        if (value is byte[] bytes)
        {
            return BitConverter.ToString(bytes);
        }
        if (value is char c)
        {
            return "U+" + ((int)c).ToString("X4");
        }
        if (value is IFormattable formattable)
        {
            return formattable.ToString(null, CultureInfo.InvariantCulture);
        }
        return value.ToString();
    }

    static void Main()
    {
        CultureInfo.CurrentCulture = CultureInfo.InvariantCulture;
        object[] sources = { true, false, 'A', (sbyte)-5, (byte)200, (short)-300, (ushort)65535, -70000, 4000000000u, -5000000000L, 18000000000000000000UL, 2.5f, -3.5, 1e20, 12.75m, "123", "-1", null, DBNull.Value, new DateTime(2020, 1, 2) };
        string[] targets = { "Boolean", "Char", "SByte", "Byte", "Int16", "UInt16", "Int32", "UInt32", "Int64", "UInt64", "Single", "Double", "Decimal", "String" };
        foreach (object source in sources)
        {
            StringBuilder line = new StringBuilder(source == null ? "null" : source.GetType().Name + "(" + Show(source) + ")");
            foreach (string target in targets)
            {
                string text;
                try
                {
                    object value;
                    switch (target)
                    {
                        case "Boolean": value = Convert.ToBoolean(source); break;
                        case "Char": value = Convert.ToChar(source); break;
                        case "SByte": value = Convert.ToSByte(source); break;
                        case "Byte": value = Convert.ToByte(source); break;
                        case "Int16": value = Convert.ToInt16(source); break;
                        case "UInt16": value = Convert.ToUInt16(source); break;
                        case "Int32": value = Convert.ToInt32(source); break;
                        case "UInt32": value = Convert.ToUInt32(source); break;
                        case "Int64": value = Convert.ToInt64(source); break;
                        case "UInt64": value = Convert.ToUInt64(source); break;
                        case "Single": value = Convert.ToSingle(source); break;
                        case "Double": value = Convert.ToDouble(source); break;
                        case "Decimal": value = Convert.ToDecimal(source); break;
                        default: value = Convert.ToString(source); break;
                    }
                    text = value == null ? "null" : Show(value);
                }
                catch (Exception e)
                {
                    text = e.GetType().Name;
                }
                line.Append(' ').Append(target).Append('=').Append(text);
            }
            Console.WriteLine(line);
        }

        Console.WriteLine(Convert.ToInt32(2.5) + " " + Convert.ToInt32(3.5) + " " + Convert.ToInt32(-2.5) + " " + Convert.ToInt32(2.4999f) + " " + Convert.ToInt64(1e18) + " " + Convert.ToByte(254.5) + " " + Convert.ToInt32(12.5m) + " " + Convert.ToInt32(13.5m) + " " + Convert.ToUInt32(-0.4));
        Try("int from 2.5e9", () => Convert.ToInt32(2.5e9));
        Try("byte from 255.5", () => Convert.ToByte(255.5f));
        Try("sbyte from -128.5", () => Convert.ToSByte(-128.5));
        Try("char from double", () => Convert.ToChar(1.0));
        Try("char from string", () => Convert.ToChar("ab"));
        Try("char null string", () => Convert.ToChar((string)null));
        Try("bool from string", () => Convert.ToBoolean(" TRUE "));
        Try("bool from bad string", () => Convert.ToBoolean("yes"));
        Try("int from string provider", () => Convert.ToInt32("1,000", CultureInfo.InvariantCulture));
        Try("double from string", () => Convert.ToDouble("1.5e3"));
        Try("decimal from string", () => Convert.ToDecimal("1.5e3"));
        Try("int from object", () => Convert.ToInt32(new object()));
        Try("datetime to int", () => Convert.ToInt32(new DateTime(1)));
        Try("decimal to char", () => ((IConvertible)1m).ToChar(null));
        Try("bool to char", () => ((IConvertible)true).ToChar(null));
        Try("char to bool", () => Convert.ToBoolean('x'));

        Console.WriteLine(Convert.ToString(255, 2) + " " + Convert.ToString(255, 8) + " " + Convert.ToString(-1, 16) + " " + Convert.ToString((short)-1, 2) + " " + Convert.ToString((byte)10, 16) + " " + Convert.ToString(long.MinValue, 8) + " " + Convert.ToString(-12L, 10));
        Console.WriteLine(Convert.ToInt32("ff", 16) + " " + Convert.ToInt32("0x1F", 16) + " " + Convert.ToInt32("-12", 10) + " " + Convert.ToInt32("777", 8) + " " + Convert.ToByte("11111111", 2) + " " + Convert.ToSByte("80", 16) + " " + Convert.ToInt16("8000", 16) + " " + Convert.ToUInt64("ffffffffffffffff", 16) + " " + Convert.ToInt64("-9223372036854775808", 10) + " " + Convert.ToInt32(null, 16));
        Try("base 3", () => Convert.ToString(5, 3));
        Try("parse base 3", () => Convert.ToInt32("1", 3));
        Try("negative hex", () => Convert.ToInt32("-1", 16));
        Try("junk", () => Convert.ToInt32("12z", 10));
        Try("no digits", () => Convert.ToInt32("z", 16));
        Try("empty", () => Convert.ToInt32("", 16));
        Try("int overflow", () => Convert.ToInt32("2147483648", 10));
        Try("byte overflow", () => Convert.ToByte("100", 16));
        Try("uint negative", () => Convert.ToUInt32("-1", 10));

        Try("ChangeType int", () => Convert.ChangeType("42", typeof(int)));
        Try("ChangeType double code", () => Convert.ChangeType(7, TypeCode.Double));
        Try("ChangeType same", () => Convert.ChangeType(new Version(1, 2), typeof(Version)));
        Try("ChangeType object", () => Convert.ChangeType(5, typeof(object)));
        Try("ChangeType null ref", () => Convert.ChangeType(null, typeof(string)));
        Try("ChangeType null value", () => Convert.ChangeType(null, typeof(int)));
        Try("ChangeType null code", () => Convert.ChangeType(null, TypeCode.Empty));
        Try("ChangeType not convertible", () => Convert.ChangeType(new object(), typeof(int)));
        Try("ChangeType DBNull code", () => Convert.ChangeType(1, TypeCode.DBNull));
        Try("ChangeType bad code", () => Convert.ChangeType(1, (TypeCode)17));
        Try("ChangeType to Version", () => Convert.ChangeType(1, typeof(Version)));
        Try("ToType decimal", () => ((IConvertible)5).ToType(typeof(decimal), null));
        Try("ChangeType null type", () => Convert.ChangeType(1, (Type)null));
        Console.WriteLine(Convert.GetTypeCode(null) + " " + Convert.GetTypeCode(1.5m) + " " + Convert.GetTypeCode("s") + " " + Convert.GetTypeCode(new object()) + " " + Convert.GetTypeCode(DBNull.Value) + " " + Convert.GetTypeCode(DateTime.MinValue) + " " +
                          Convert.IsDBNull(DBNull.Value) + " " + Convert.IsDBNull(null) + " " + (Convert.DBNull == DBNull.Value) + " [" + DBNull.Value + "] " + 'c'.GetTypeCode() + " " + 1.5f.GetTypeCode() + " " + true.GetTypeCode());

        byte[] data = Encoding.ASCII.GetBytes("IronNet base64 test with enough bytes to need a line break when the option asks for one, yes!");
        string encoded = Convert.ToBase64String(data);
        string broken = Convert.ToBase64String(data, Base64FormattingOptions.InsertLineBreaks);
        Console.WriteLine(encoded);
        Console.WriteLine(broken.Replace("\r\n", "|"));
        Console.WriteLine(Convert.ToBase64String(new byte[] { 1 }) + " " + Convert.ToBase64String(new byte[] { 1, 2 }) + " " + Convert.ToBase64String(new byte[] { 1, 2, 3 }) + " [" + Convert.ToBase64String(new byte[0]) + "] " + Convert.ToBase64String(data, 3, 5));
        char[] outChars = new char[13];
        Console.WriteLine(Convert.ToBase64CharArray(data, 0, 7, outChars, 1) + " " + new string(outChars, 1, 12));
        Console.WriteLine(Encoding.ASCII.GetString(Convert.FromBase64String(broken)) == Encoding.ASCII.GetString(data));
        foreach (string text in new[] { "AQ==", "AQI=", "AQID", " A Q I D ", "AQ==  ", "QR==", "QUJD\r\nREVG", "", "   ", "A", "AQ=", "AQ==A", "AQ==AQ==", "A===", "AQ!D", "AQéD", "=AAA", "AA=A", "AQ\tID" })
        {
            Try("FromBase64 \"" + text.Replace("\r\n", "\\r\\n").Replace("\t", "\\t") + "\"", () => Convert.FromBase64String(text));
        }
        Try("FromBase64CharArray", () => Convert.FromBase64CharArray("xxAQIDxx".ToCharArray(), 2, 4));
        Try("ToBase64 bad option", () => Convert.ToBase64String(data, (Base64FormattingOptions)2));
        Try("ToBase64 null", () => Convert.ToBase64String(null));
        Try("ToBase64 range", () => Convert.ToBase64String(data, 1, data.Length));
        Try("ToBase64CharArray small", () => Convert.ToBase64CharArray(data, 0, 9, new char[11], 0));

        Console.WriteLine(BitConverter.IsLittleEndian == (BitConverter.GetBytes(1)[0] == 1));
        Console.WriteLine(BitConverter.ToInt32(BitConverter.GetBytes(-123456), 0) + " " + BitConverter.ToInt16(BitConverter.GetBytes((short)-2), 0) + " " + BitConverter.ToInt64(BitConverter.GetBytes(long.MinValue), 0) + " " +
                          BitConverter.ToUInt16(BitConverter.GetBytes((ushort)65000), 0) + " " + BitConverter.ToUInt32(BitConverter.GetBytes(4000000000u), 0) + " " + BitConverter.ToUInt64(BitConverter.GetBytes(ulong.MaxValue), 0) + " " +
                          BitConverter.ToChar(BitConverter.GetBytes('€'), 0) + " " + BitConverter.ToSingle(BitConverter.GetBytes(-1.25f), 0) + " " + BitConverter.ToDouble(BitConverter.GetBytes(Math.PI), 0).ToString("R") + " " +
                          BitConverter.ToBoolean(BitConverter.GetBytes(true), 0) + " " + BitConverter.GetBytes(false)[0] + " " + BitConverter.GetBytes(1.0).Length + " " + BitConverter.GetBytes('x').Length);
        byte[] le = BitConverter.GetBytes(0x01020304);
        Console.WriteLine(BitConverter.ToString(BitConverter.IsLittleEndian ? le : new[] { le[3], le[2], le[1], le[0] }) + " " + BitConverter.ToInt32(new byte[] { 0, 1, 0, 0, 0, 9 }, 1) * (BitConverter.IsLittleEndian ? 1 : 0));
        Console.WriteLine(BitConverter.DoubleToInt64Bits(-2.0).ToString("X") + " " + BitConverter.Int64BitsToDouble(0x3FF0000000000000) + " " + BitConverter.SingleToInt32Bits(1.5f).ToString("X") + " " + BitConverter.Int32BitsToSingle(0x40490FDB).ToString("R") + " " +
                          BitConverter.DoubleToUInt64Bits(double.NaN).ToString("X") + " " + BitConverter.UInt32BitsToSingle(0x7F800000) + " " + BitConverter.SingleToUInt32Bits(-0.0f).ToString("X") + " " + BitConverter.UInt64BitsToDouble(1).ToString("R"));
        Console.WriteLine(BitConverter.ToString(new byte[] { 0x7F, 0x2C, 0x4A, 0x00 }) + " " + BitConverter.ToString(new byte[] { 1, 2, 3 }, 1) + " " + BitConverter.ToString(new byte[] { 1, 2, 3 }, 0, 2) + " [" + BitConverter.ToString(new byte[0]) + "]");
        Try("ToString at end", () => BitConverter.ToString(new byte[] { 1 }, 1));
        Try("ToInt32 short", () => BitConverter.ToInt32(new byte[3], 0));
        Try("ToInt32 index", () => BitConverter.ToInt32(new byte[4], 4));
        Try("ToInt32 negative", () => BitConverter.ToInt32(new byte[4], -1));
        Try("ToInt32 null", () => BitConverter.ToInt32(null, 0));
        Try("ToBoolean index", () => BitConverter.ToBoolean(new byte[1], 1));
        Try("ToString range", () => BitConverter.ToString(new byte[2], 1, 2));
        Try("ToString index", () => BitConverter.ToString(new byte[2], 3));
    }
}
