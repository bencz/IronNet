using System;
using System.Collections.Generic;
using System.Text;

// String members against .NET: ordinal searches, manipulation, splitting, formatting, and the exceptions their
// argument checks throw. Culture-sensitive comparisons are left out (IronNet runs in globalization-invariant mode).
class StringApiTest
{
    static void Show(string label, object value)
    {
        Console.WriteLine(label + ": [" + (value ?? "null") + "]");
    }

    static void Try(string label, Func<object> action)
    {
        try
        {
            object result = action();
            if (result is string[] parts)
            {
                result = parts.Length + ":" + string.Join("|", parts);
            }
            Show(label, result);
        }
        catch (Exception e)
        {
            Console.WriteLine(label + ": " + e.GetType().FullName + ": " + e.Message);
            if (e is ArgumentException ae)
            {
                Console.WriteLine("  param=" + (ae.ParamName ?? "null"));
            }
        }
    }

    static void Main()
    {
        string s = "Hello, World";
        Show("indexer", s[4]);
        int sum = 0;
        foreach (char c in s)
        {
            sum += c;
        }
        Show("foreach sum", sum);
        Try("indexer out of range", () => s[20]);

        Try("Substring(7)", () => s.Substring(7));
        Try("Substring(0,5)", () => s.Substring(0, 5));
        Try("Substring(13)", () => s.Substring(13));
        Try("Substring(-1)", () => s.Substring(-1));
        Try("Substring(3,20)", () => s.Substring(3, 20));
        Try("Substring(3,-2)", () => s.Substring(3, -2));

        Try("IndexOf('o')", () => s.IndexOf('o'));
        Try("IndexOf('o',5)", () => s.IndexOf('o', 5));
        Try("IndexOf('o',5,2)", () => s.IndexOf('o', 5, 2));
        Try("IndexOf('o',13)", () => s.IndexOf('o', 13));
        Try("IndexOf('o',5,10)", () => s.IndexOf('o', 5, 10));
        Try("LastIndexOf('o')", () => s.LastIndexOf('o'));
        Try("LastIndexOf('o',5)", () => s.LastIndexOf('o', 5));
        Try("LastIndexOf('o',12)", () => s.LastIndexOf('o', 12));
        Try("IndexOf(\"World\", Ordinal)", () => s.IndexOf("World", StringComparison.Ordinal));
        Try("IndexOf(\"world\", OrdinalIgnoreCase)", () => s.IndexOf("world", StringComparison.OrdinalIgnoreCase));
        Try("IndexOf(\"\", Ordinal)", () => s.IndexOf("", StringComparison.Ordinal));
        Try("IndexOf(\"l\", 5, Ordinal)", () => s.IndexOf("l", 5, StringComparison.Ordinal));
        Try("LastIndexOf(\"l\", Ordinal)", () => s.LastIndexOf("l", StringComparison.Ordinal));
        Try("LastIndexOf(\"\", Ordinal)", () => s.LastIndexOf("", StringComparison.Ordinal));
        Try("LastIndexOf(\"LL\", OrdinalIgnoreCase)", () => s.LastIndexOf("LL", StringComparison.OrdinalIgnoreCase));
        Try("IndexOf(null, Ordinal)", () => s.IndexOf((string)null, StringComparison.Ordinal));
        Try("IndexOf(x, (StringComparison)9)", () => s.IndexOf("x", (StringComparison)9));
        Try("IndexOfAny", () => s.IndexOfAny(new[] { 'W', ',' }));
        Try("IndexOfAny(start)", () => s.IndexOfAny(new[] { 'l' }, 4));
        Try("LastIndexOfAny", () => s.LastIndexOfAny(new[] { 'l', 'H' }));
        Try("LastIndexOfAny(range)", () => s.LastIndexOfAny(new[] { 'l' }, 5, 3));
        Try("Contains(World)", () => s.Contains("World"));
        Try("Contains(world)", () => s.Contains("world"));
        Try("Contains('W')", () => s.Contains('W'));
        Try("Contains(null)", () => s.Contains((string)null));

        Try("StartsWith(Hell, Ordinal)", () => s.StartsWith("Hell", StringComparison.Ordinal));
        Try("StartsWith(hell, OrdinalIgnoreCase)", () => s.StartsWith("hell", StringComparison.OrdinalIgnoreCase));
        Try("EndsWith(rld, Ordinal)", () => s.EndsWith("rld", StringComparison.Ordinal));
        Try("EndsWith('d')", () => s.EndsWith('d'));
        Try("StartsWith('H')", () => s.StartsWith('H'));
        Try("Equals(OrdinalIgnoreCase)", () => string.Equals("ABC", "abc", StringComparison.OrdinalIgnoreCase));
        Try("CompareOrdinal(a,c)", () => string.CompareOrdinal("a", "c"));
        Try("CompareOrdinal(abcd,ab)", () => string.CompareOrdinal("abcd", "ab"));
        Try("CompareOrdinal(range)", () => string.CompareOrdinal("xabc", 1, "abd", 0, 3));
        Try("Compare(Ordinal)", () => string.Compare("b", "a", StringComparison.Ordinal));
        Try("Compare(OrdinalIgnoreCase)", () => string.Compare("a", "C", StringComparison.OrdinalIgnoreCase));
        Try("Compare(null,a)", () => string.Compare(null, "a", StringComparison.Ordinal));

        Try("ToUpperInvariant", () => "straße ÀéÎ ǅ".ToUpperInvariant());
        Try("ToLowerInvariant", () => "ÀÉÎ İ Ǆ".ToLowerInvariant());
        Try("Trim", () => "  \t a b \n ".Trim());
        Try("TrimStart", () => "xxaxx".TrimStart('x'));
        Try("TrimEnd", () => "xxaxx".TrimEnd('x'));
        Try("Trim(chars)", () => "-=a=-".Trim('-', '='));
        Try("PadLeft", () => "7".PadLeft(3, '0'));
        Try("PadRight", () => "7".PadRight(3) + "|");
        Try("PadLeft(-1)", () => "7".PadLeft(-1));
        Try("Insert", () => s.Insert(5, "!!!"));
        Try("Insert(99)", () => s.Insert(99, "x"));
        Try("Remove(5)", () => s.Remove(5));
        Try("Remove(5,2)", () => s.Remove(5, 2));
        Try("Remove(5,20)", () => s.Remove(5, 20));
        Try("Replace(char)", () => s.Replace('l', 'L'));
        Try("Replace(string)", () => s.Replace("l", "[l]"));
        Try("Replace(string, null)", () => s.Replace("l", null));
        Try("Replace(empty)", () => s.Replace("", "x"));
        Try("Replace(OrdinalIgnoreCase)", () => s.Replace("WORLD", "There", StringComparison.OrdinalIgnoreCase));
        Try("Split(',')", () => "a,b,,c".Split(','));
        Try("Split(',', RemoveEmpty)", () => "a,b,,c".Split(new[] { ',' }, StringSplitOptions.RemoveEmptyEntries));
        Try("Split(count 2)", () => "a,b,,c".Split(new[] { ',' }, 2));
        Try("Split(whitespace)", () => " a  b\tc ".Split());
        Try("Split(string)", () => "a::b::c".Split(new[] { "::" }, StringSplitOptions.None));
        Try("Split(trim)", () => " a , b ,  , c ".Split(',', StringSplitOptions.TrimEntries | StringSplitOptions.RemoveEmptyEntries));
        Try("Split(strings)", () => "a-b_c-_d".Split(new[] { "-", "_" }, StringSplitOptions.None));
        Try("Split(count 0)", () => "a,b".Split(new[] { ',' }, 0));
        Try("Split(count -1)", () => "a,b".Split(new[] { ',' }, -1));
        Try("Join", () => string.Join(", ", new[] { "a", null, "c" }));
        Try("Join(objects)", () => string.Join("-", new object[] { 1, null, "x" }));
        Try("Join(range)", () => string.Join("+", new[] { "a", "b", "c", "d" }, 1, 2));
        Try("Join(enumerable)", () => string.Join("/", new List<string> { "x", "y" }));
        Try("Join<T>", () => string.Join(";", new List<int> { 1, 2, 3 }));
        Try("Join(char)", () => string.Join('|', "p", "q"));
        Try("Concat(4)", () => string.Concat("a", "b", "c", "d"));
        Try("Concat(objects)", () => string.Concat(1, null, "z", 'c'));
        Try("Concat(enumerable)", () => string.Concat(new List<string> { "m", null, "n" }));
        Try("Concat(same)", () => object.ReferenceEquals(string.Concat(s, ""), s));
        Try("Format", () => string.Format("{0}-{1,3}-{2,-3}|{0}", "a", 7, "b"));
        Try("Format(braces)", () => string.Format("{{{0}}}", 5));
        Try("Format(bad)", () => string.Format("{0", 1));
        Try("Format(index)", () => string.Format("{1}", 1));
        Try("Format(closing)", () => string.Format("a}b", 1));
        Try("Format(null format)", () => string.Format(null, 1));
        Try("ToCharArray", () => new string("abcdef".ToCharArray(1, 3)));
        Try("ToCharArray(bad)", () => "abc".ToCharArray(1, 9));
        Try("CopyTo", () =>
        {
            char[] buffer = new char[5];
            "hello".CopyTo(1, buffer, 0, 3);
            return new string(buffer, 0, 3);
        });
        Try("IsNullOrWhiteSpace", () => string.IsNullOrWhiteSpace("  \t"));
        Try("char.IsLetter('é')", () => char.IsLetter('é'));
        Try("char.IsUpper('Ä')", () => char.IsUpper('Ä'));
        Try("char.ToUpper('é')", () => char.ToUpperInvariant('é'));
        Try("char.IsWhiteSpace(nbsp)", () => char.IsWhiteSpace(' '));
        Try("char.IsDigit('٣')", () => char.IsDigit('٣'));
        Try("char.GetNumericValue('½')", () => char.GetNumericValue('½'));
        Try("char.GetUnicodeCategory('$')", () => char.GetUnicodeCategory('$'));
        Try("char.IsPunctuation('!')", () => char.IsPunctuation('!'));
        Try("char.IsSymbol('+')", () => char.IsSymbol('+'));
        Try("ConvertFromUtf32", () => char.ConvertFromUtf32(0x1F600).Length);
        Try("ConvertToUtf32", () => char.ConvertToUtf32("a\U0001F600", 1));
        Try("ConvertToUtf32(bad)", () => char.ConvertToUtf32("\uDC00", 0));
        Try("char.Parse(xy)", () => char.Parse("xy"));

        StringBuilder sb = new StringBuilder("abc");
        sb.Append(1).Append('x', 3).Append(new[] { 'p', 'q' }).Append(true).Append((object)null).Append("hello", 1, 2);
        Show("sb", sb.ToString());
        sb.Insert(0, "[").Insert(sb.Length, ']').Replace('x', 'y').Replace("bc", "BC");
        Show("sb2", sb);
        sb.Remove(1, 2);
        Show("sb3", sb + " len=" + sb.Length);
        sb.Length = 3;
        sb.Length = 5;
        Show("sb4", sb.ToString().Replace('\0', '0'));
        sb[0] = '<';
        Show("sb5", sb[0]);
        Try("sb indexer get", () => sb[99]);
        Try("sb indexer set", () => { sb[99] = 'x'; return null; });
        Try("sb Remove bad", () => sb.Remove(2, 10));
        Try("sb ToString(1,2)", () => sb.ToString(1, 2));
        Try("sb AppendFormat", () => new StringBuilder().AppendFormat("{0:D}|{1}", 5, "t").ToString());
        Try("sb Insert count", () => new StringBuilder("ab").Insert(1, "xy", 3).ToString());
        Try("sb capacity", () => new StringBuilder(10, 5));
        Try("sb Equals", () => new StringBuilder("q").Equals(new StringBuilder("q")));
    }
}
