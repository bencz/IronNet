using System;

static class Broken
{
    public static int Runs;
    public static int Value = Compute();

    static int Compute()
    {
        Runs++;
        throw new InvalidOperationException("initializer failed");
    }
}

class TypeInitFailureTest
{
    static Exception Touch()
    {
        try
        {
            Console.WriteLine(Broken.Value);
            return null;
        }
        catch (Exception exception)
        {
            return exception;
        }
    }

    static int Main()
    {
        Exception first = Touch();
        Exception second = Touch();
        TypeInitializationException wrapped = first as TypeInitializationException;

        Console.WriteLine(first.GetType().FullName);
        Console.WriteLine(wrapped.TypeName);
        Console.WriteLine(first.Message);
        Console.WriteLine(first.InnerException.GetType().FullName + ": " + first.InnerException.Message);
        Console.WriteLine("same exception: " + ReferenceEquals(first, second));
        return 0;
    }
}
