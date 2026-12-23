using System;
using System.IO;

// Console input against .NET, reading examples/ConsoleReadTest.stdin: ReadLine with LF and CRLF endings and an empty
// line, Read through multi-byte UTF-8 (a surrogate pair included), a line longer than the input buffers, Peek and
// ReadToEnd on Console.In, the end of the input, and SetIn.
class ConsoleReadTest
{
    static string Units(string s)
    {
        if (s == null)
        {
            return "null";
        }
        string text = "";
        for (int i = 0; i < s.Length; i++)
        {
            text += (i == 0 ? "" : ",") + ((int)s[i]).ToString("X");
        }
        return text;
    }

    static void Main()
    {
        Console.WriteLine("[" + Console.ReadLine() + "]");
        Console.WriteLine(Units(Console.ReadLine()));
        Console.WriteLine("[" + Console.ReadLine() + "]");

        string units = "";
        int c;
        while ((c = Console.Read()) != '\n')
        {
            units += c.ToString("X") + " ";
        }
        Console.WriteLine(units);

        string longLine = Console.ReadLine();
        Console.WriteLine(longLine.Length + " " + (longLine == new string('x', 5000)));
        Console.WriteLine(Console.In.Peek() + " " + Units(Console.In.ReadLine()));
        Console.WriteLine("[" + Console.In.ReadToEnd() + "]");
        Console.WriteLine(Units(Console.ReadLine()) + " " + Console.Read() + " " + Console.In.Peek() + " [" + Console.In.ReadToEnd() + "]");

        Console.SetIn(new StringReader("a\nb"));
        Console.WriteLine(Console.ReadLine() + " " + (char)Console.Read() + " " + Console.Read() + " " + Units(Console.ReadLine()));
        Console.SetIn(TextReader.Null);
        Console.WriteLine(Units(Console.ReadLine()) + " " + Console.Read());
    }
}
