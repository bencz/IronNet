using System;

class UnhandledExceptionTest
{
    static void Fail()
    {
        throw new InvalidOperationException("nobody catches this");
    }

    static void Main()
    {
        Console.WriteLine("before the exception");
        try
        {
            Fail();
        }
        catch (InvalidOperationException inner)
        {
            throw new ArgumentException("rethrown with context", inner);
        }
    }
}
