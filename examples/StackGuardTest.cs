using System;
using System.Runtime.CompilerServices;
using System.Threading;

// RuntimeHelpers.TryEnsureSufficientExecutionStack and EnsureSufficientExecutionStack: true with an ample stack,
// false (and InsufficientExecutionStackException) before a deep recursion overflows, on the main thread and on a new
// thread, on threads started with a maxStackSize, and the constructors of InsufficientExecutionStackException and of
// Thread with maxStackSize.
class StackGuardTest
{
    static int Recurse(int depth, out bool threw)
    {
        if (!RuntimeHelpers.TryEnsureSufficientExecutionStack())
        {
            threw = false;
            try
            {
                RuntimeHelpers.EnsureSufficientExecutionStack();
            }
            catch (InsufficientExecutionStackException exception)
            {
                threw = exception.Message.Length > 0;
            }
            return depth;
        }
        if (depth > 10000000)
        {
            threw = false;
            return -1;
        }
        return Recurse(depth + 1, out threw);
    }

    static void Probe(string name)
    {
        Console.WriteLine(name + " shallow: " + RuntimeHelpers.TryEnsureSufficientExecutionStack());
        RuntimeHelpers.EnsureSufficientExecutionStack();
        int depth = Recurse(0, out bool threw);
        Console.WriteLine(name + " guard stopped a deep recursion: " + (depth > 100) + ", Ensure threw: " + threw);
        Console.WriteLine(name + " after unwinding: " + RuntimeHelpers.TryEnsureSufficientExecutionStack());
    }

    static void Main()
    {
        Probe("main");
        Thread thread = new Thread(() => Probe("thread"));
        thread.Start();
        thread.Join();

        Thread sized = new Thread(() => Probe("4 MiB thread"), 4 * 1024 * 1024);
        sized.Start();
        sized.Join();
        Thread parameterized = new Thread(state => Probe((string)state), 2 * 1024 * 1024);
        parameterized.Start("2 MiB thread");
        parameterized.Join();
        Thread defaultSize = new Thread(() => Probe("0-byte thread"), 0);
        defaultSize.Start();
        defaultSize.Join();

        foreach (int size in new[] { -1, int.MinValue })
        {
            try
            {
                new Thread(() => { }, size);
            }
            catch (ArgumentOutOfRangeException exception)
            {
                Console.WriteLine(exception.ParamName + ": " + exception.Message);
            }
        }
        try
        {
            new Thread((ThreadStart)null, -1);
        }
        catch (ArgumentException exception)
        {
            Console.WriteLine(exception.GetType().Name + " " + exception.ParamName);
        }
        try
        {
            new Thread((ParameterizedThreadStart)null, 0);
        }
        catch (ArgumentException exception)
        {
            Console.WriteLine(exception.GetType().Name + " " + exception.ParamName);
        }

        InsufficientExecutionStackException plain = new InsufficientExecutionStackException();
        Console.WriteLine(plain.Message);
        Console.WriteLine(plain.HResult.ToString("X8"));
        Console.WriteLine(new InsufficientExecutionStackException(null).Message == plain.Message);
        Console.WriteLine(new InsufficientExecutionStackException("custom").Message);
        InsufficientExecutionStackException inner = new InsufficientExecutionStackException(null, new InvalidOperationException("inner"));
        Console.WriteLine(inner.Message == plain.Message);
        Console.WriteLine(inner.InnerException.Message);
        Console.WriteLine(plain is SystemException);
    }
}
