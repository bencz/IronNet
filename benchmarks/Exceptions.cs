using System;

// Exceptions thrown and caught across frames, try/finally without a throw, and a filter.
class Exceptions
{
    static int finallyCount;

    static void Thrower(int depth, int value)
    {
        if (depth == 0)
        {
            throw new InvalidOperationException("v");
        }
        try
        {
            Thrower(depth - 1, value);
        }
        finally
        {
            finallyCount++;
        }
    }

    static int Guarded(int i)
    {
        try
        {
            return i + 1;
        }
        finally
        {
            finallyCount++;
        }
    }

    static void Main(string[] args)
    {
        int scale = args.Length > 0 ? int.Parse(args[0]) : 1;
        int caught = 0;
        int filtered = 0;
        for (int i = 0; i < 15000 * scale; i++)
        {
            try
            {
                Thrower(i % 4, i);
            }
            catch (InvalidOperationException e) when (e.Message == "v")
            {
                caught++;
            }
            catch (Exception)
            {
                filtered++;
            }
        }
        long sum = 0;
        for (int i = 0; i < 600000 * scale; i++)
        {
            sum += Guarded(i);
        }
        Console.WriteLine("caught " + caught + " " + filtered + " finally " + finallyCount + " sum " + sum);
    }
}
