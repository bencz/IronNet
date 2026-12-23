#define DEBUG
using System;
using System.Diagnostics;

// A failed Debug.Assert in code compiled with DEBUG ends the process through Environment.FailFast, as .NET does when
// no debugger is attached; the passing assertion before it does nothing.
class DebugAssertTest
{
    static void Main()
    {
        Debug.Assert(true, "not shown");
        Console.WriteLine("before");
        try
        {
            Debug.Assert(false, "the message", "the detail {0}", 42);
        }
        finally
        {
            Console.WriteLine("finally must not run");
        }
    }
}
