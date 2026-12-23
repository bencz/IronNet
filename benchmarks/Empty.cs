using System;

// Startup cost: loading the corlib and the program, and printing one line. The runner reports it beside the other
// benchmarks, whose times include it.
class Empty
{
    static void Main()
    {
        Console.WriteLine("empty");
    }
}
