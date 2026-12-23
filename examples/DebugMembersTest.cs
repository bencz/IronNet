#define DEBUG
using System;
using System.Diagnostics;
using System.Threading;

// The Debug members of the .NET Standard 2.0 contract in code compiled with DEBUG: the writes go to the debugger or
// the system log, never to standard output; the indent level is per thread and clamped at zero; the indent size is
// clamped at zero; AutoFlush is always true.
class DebugMembersTest
{
    static void Main()
    {
        Debug.Write("w");
        Debug.Write((object)1);
        Debug.Write("m", "category");
        Debug.Write((object)2, null);
        Debug.WriteLine("line");
        Debug.WriteLine((object)3);
        Debug.WriteLine("x {0} {1}", 4, 5);
        Debug.WriteLine("m", "category");
        Debug.WriteLine((object)6, "category");
        Debug.WriteIf(true, "a");
        Debug.WriteIf(true, (object)7);
        Debug.WriteIf(false, "b", "c");
        Debug.WriteIf(true, (object)8, "c");
        Debug.WriteLineIf(true, "a");
        Debug.WriteLineIf(true, (object)9);
        Debug.WriteLineIf(true, "b", "c");
        Debug.WriteLineIf(false, (object)10, "c");
        Debug.Print("p");
        Debug.Print("p {0}", 11);
        Debug.Flush();
        Debug.Close();
        Debug.Assert(true);
        Debug.Assert(true, "message");
        Debug.Assert(true, "message", "detail");
        Debug.Assert(true, "message", "detail {0}", 12);

        Console.WriteLine(Debug.IndentLevel + " " + Debug.IndentSize + " " + Debug.AutoFlush);
        Debug.Indent();
        Debug.Indent();
        Debug.Unindent();
        Console.WriteLine(Debug.IndentLevel);
        int other = -1;
        Thread thread = new Thread(() => { Debug.Indent(); Debug.Indent(); other = Debug.IndentLevel; });
        thread.Start();
        thread.Join();
        Console.WriteLine(other + " " + Debug.IndentLevel);
        Debug.IndentLevel = -3;
        Debug.Unindent();
        Console.WriteLine(Debug.IndentLevel);
        Debug.IndentSize = -1;
        Console.WriteLine(Debug.IndentSize);
        Debug.IndentSize = 2;
        Debug.AutoFlush = false;
        Console.WriteLine(Debug.IndentSize + " " + Debug.AutoFlush);
    }
}
