using System;
using System.IO;
using System.Text;

// The Console and TextWriter overload families against .NET: each overload writes its argument's own text (a char is
// not written as a number, a float not as a double), composite formats, redirection with SetOut, and readers over
// strings.
class ConsoleWriteTest
{
    static void Main()
    {
        Console.Write('a');
        Console.Write(true);
        Console.Write(7L);
        Console.Write(7u);
        Console.Write(7UL);
        Console.Write(0.1f);
        Console.Write(0.1);
        Console.Write(new[] { 'x', 'y' });
        Console.Write(new[] { 'p', 'q', 'r' }, 1, 2);
        Console.Write((object)null);
        Console.Write((string)null);
        Console.Write("{0}-{1}", 1, 2);
        Console.Write("{0}{1}{2}", "a", "b", "c");
        Console.Write("{0}{1}{2}{3}", "w", "x", "y", "z");
        Console.WriteLine();
        Console.WriteLine('b');
        Console.WriteLine(ulong.MaxValue);
        Console.WriteLine(float.MaxValue);
        Console.WriteLine(new[] { 'c', 'd' });
        Console.WriteLine(new[] { 'c', 'd', 'e' }, 1, 1);
        Console.WriteLine("x={0}", 5);
        Console.WriteLine("{0}/{1}", 1, 2);
        Console.WriteLine("{0}/{1}/{2}", 1, 2, 3);
        Console.WriteLine("{0}/{1}/{2}/{3}", 1, 2, 3, 4);
        Console.WriteLine((object)3.5);
        Console.WriteLine("héllo ✓ \U0001F600");
        Console.WriteLine("a\0b".Length);

        TextWriter original = Console.Out;
        StringWriter captured = new StringWriter();
        Console.SetOut(captured);
        Console.Write(1);
        Console.WriteLine("two");
        Console.Out.Write('3');
        Console.SetOut(original);
        Console.WriteLine("captured: [" + captured.ToString().Replace(Environment.NewLine, "|") + "] " + (Console.Out == original));

        StringWriter writer = new StringWriter();
        writer.Write(0.1f);
        writer.Write(ulong.MaxValue);
        writer.Write(' ');
        writer.Write(new StringBuilder("sb"));
        writer.WriteLine(true);
        writer.NewLine = "<NL>";
        writer.WriteLine("x");
        Console.WriteLine(writer.ToString().Replace(Environment.NewLine, "|") + " " + writer.Encoding.WebName + " " + writer.GetStringBuilder().Length);

        TextWriter.Null.WriteLine("ignored");
        StringReader reader = new StringReader("l1\r\nl2\rl3\nl4");
        Console.WriteLine(reader.ReadLine() + "," + reader.ReadLine() + "," + reader.Read() + "," + reader.Peek() + "," + reader.ReadToEnd().Replace("\n", "|") + "," + (reader.ReadLine() == null));

        Console.WriteLine(Console.OutputEncoding.WebName + " " + Console.Out.Encoding.GetPreamble().Length);
        Console.Error.WriteLine("to stderr");

        // A surrogate pair split across writes is encoded as one code point; a lone surrogate becomes U+FFFD.
        Console.Write('\uD83D');
        Console.Write('\uDE00');
        Console.Write("a\uD83D");
        Console.Write("\uDE01b");
        Console.Write(new char[] { '\uD83D' });
        Console.WriteLine("c");
        Console.Out.Flush();
    }
}
