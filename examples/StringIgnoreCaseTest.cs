using System;
using System.Collections.Generic;

// Ordinal ignore-case comparison, case mapping and character splitting against .NET in invariant mode, on strings that
// mix ASCII runs with code units outside ASCII: letters whose simple mappings cross into ASCII (dotless i, long s,
// Kelvin sign), Latin-1 and Greek letters, surrogate pairs (Deseret), unpaired surrogates, and runs that end exactly
// where the native ASCII loops stop.
class StringIgnoreCaseTest
{
    static string Hex(string s)
    {
        if (s == null)
        {
            return "null";
        }
        List<string> parts = new List<string>();
        foreach (char c in s)
        {
            parts.Add(c < 0x80 && c >= 0x20 ? c.ToString() : "\\u" + ((int)c).ToString("X4"));
        }
        return string.Concat(parts);
    }

    static int Sign(int value) => value < 0 ? -1 : value > 0 ? 1 : 0;

    static void Main()
    {
        string[] samples =
        {
            "", "a", "A", "hello world", "HELLO WORLD", "Hello World!", "hello world?", "abcıdef", "ABCIDEF",
            "abcidef", "ſome", "SOME", "some", "Kelvin", "kelvin", "KELVIN", "straße", "STRASSE",
            "école", "ÉCOLE", "σοφία", "ΣΟΦΙΑ",
            "x𐐀y", "X𐐨Y", "x𐐨y", "tail\uD800", "TAIL\uD800", "\uDC00lead", "\uDC00LEAD",
            "mixed ASCII then ÿ then ASCII again", "MIXED ascii THEN Ÿ THEN ascii AGAIN", "@[`{", "`{@[",
        };

        foreach (string s in samples)
        {
            Console.WriteLine(Hex(s) + " upper=" + Hex(s.ToUpperInvariant()) + " lower=" + Hex(s.ToLowerInvariant()) +
                              " sameUpper=" + ReferenceEquals(s, s.ToUpperInvariant()) + " sameLower=" + ReferenceEquals(s, s.ToLower()));
        }

        for (int i = 0; i < samples.Length; i++)
        {
            for (int j = 0; j < samples.Length; j++)
            {
                string a = samples[i];
                string b = samples[j];
                int compare = Sign(string.Compare(a, b, StringComparison.OrdinalIgnoreCase));
                bool equals = string.Equals(a, b, StringComparison.OrdinalIgnoreCase);
                if (compare != 0 || equals || i == j)
                {
                    Console.Write(i + "," + j + ":" + compare + (equals ? "=" : "") + " ");
                }
            }
            Console.WriteLine();
        }

        string text = "The Kelvin scale; THE kelvin SCALE; the KELVIN scale ıs HERE";
        Console.WriteLine("IndexOf kelvin: " + text.IndexOf("KELVIN", StringComparison.OrdinalIgnoreCase) + " " +
                          text.IndexOf("kelvin", 10, StringComparison.OrdinalIgnoreCase) + " " +
                          text.LastIndexOf("Kelvin", StringComparison.OrdinalIgnoreCase) + " " +
                          text.IndexOf("SCALE;", StringComparison.OrdinalIgnoreCase) + " " +
                          text.IndexOf("Is here", StringComparison.OrdinalIgnoreCase) + " " +
                          text.IndexOf("absent", StringComparison.OrdinalIgnoreCase));
        Console.WriteLine("StartsWith/EndsWith: " + text.StartsWith("the K", StringComparison.OrdinalIgnoreCase) + " " +
                          text.EndsWith("IS here", StringComparison.OrdinalIgnoreCase) + " " +
                          text.EndsWith("ıS HERE", StringComparison.OrdinalIgnoreCase));
        Console.WriteLine("hash equal: " + (StringComparer.OrdinalIgnoreCase.GetHashCode("Hello é") == StringComparer.OrdinalIgnoreCase.GetHashCode("HELLO É")));
        Console.WriteLine("compare range: " + Sign(string.Compare("xxHELLOyy", 2, "aHelLoB", 1, 5, StringComparison.OrdinalIgnoreCase)) + " " +
                          Sign(string.Compare("xxHELLOyy", 2, "aHelLpB", 1, 5, StringComparison.OrdinalIgnoreCase)));

        string csv = "a,b;;c, d,,é;e;";
        Console.WriteLine("split chars: " + string.Join("|", csv.Split(',', ';')));
        Console.WriteLine("split one: " + string.Join("|", csv.Split(',')));
        Console.WriteLine("split count: " + string.Join("|", csv.Split(new[] { ',', ';' }, 3)));
        Console.WriteLine("split options: " + string.Join("|", csv.Split(new[] { ',', ';' }, StringSplitOptions.RemoveEmptyEntries | StringSplitOptions.TrimEntries)));
        Console.WriteLine("split none found: " + string.Join("|", "abc".Split('x')));
        Console.WriteLine("split whitespace: " + string.Join("|", " a\tb  c d ".Split()));
        Console.WriteLine("split surrogate: " + string.Join("|", "x𐐀y\uD801z".Split('\uD801')));
    }
}
