using System;
using System.Threading;

class UnhandledThreadExceptionTest
{
    static void Main()
    {
        Console.WriteLine("starting the worker");
        Thread worker = new Thread(() => { throw new FormatException("thrown on a worker thread"); });
        worker.Start();
        worker.Join();
        Console.WriteLine("not reached on .NET");
    }
}
