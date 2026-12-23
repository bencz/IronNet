using System;
using System.Collections.Generic;

// String hashing (Marvin with a per-process seed) keeps equal strings equal and works as dictionary keys; String.Intern
// and IsInterned share the table of string literals, and reject null as .NET does.
class StringHashInternTest
{
    static void Main()
    {
        Dictionary<string, int> dictionary = new Dictionary<string, int>();
        for (int i = 0; i < 1000; i++)
        {
            dictionary["k" + i] = i;
        }
        int sum = 0;
        for (int i = 0; i < 1000; i++)
        {
            sum += dictionary["k" + i];
        }
        Console.WriteLine(sum);

        Console.WriteLine("abc".GetHashCode() == string.Concat("ab", "c").GetHashCode());
        Console.WriteLine(StringComparer.OrdinalIgnoreCase.GetHashCode("aBc") == StringComparer.OrdinalIgnoreCase.GetHashCode("ABC"));
        Console.WriteLine("".GetHashCode() == string.Concat("", "").GetHashCode());

        Console.WriteLine((object)string.Intern(string.Concat("li", "t")) == (object)"lit");
        string built = string.Concat("fresh", "Value");
        Console.WriteLine(string.IsInterned(built) == null);
        Console.WriteLine((object)string.Intern(built) == (object)built);
        Console.WriteLine((object)string.IsInterned(string.Concat("fresh", "Value")) == (object)built);
        try { string.Intern(null); } catch (ArgumentNullException e) { Console.WriteLine(e.Message); }
        try { string.IsInterned(null); } catch (ArgumentNullException e) { Console.WriteLine(e.Message); }
    }
}
