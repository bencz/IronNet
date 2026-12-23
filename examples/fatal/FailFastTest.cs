using System;

// Environment.FailFast ends the process at once: the finally block does not run, and standard error starts with
// "Process terminated.".
class FailFastTest
{
    static void Main()
    {
        Console.WriteLine("before");
        try
        {
            Environment.FailFast("fail fast message", new InvalidOperationException("the exception"));
        }
        finally
        {
            Console.WriteLine("finally must not run");
        }
    }
}
