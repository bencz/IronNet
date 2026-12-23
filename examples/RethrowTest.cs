using System;

class RethrowTest
{
    static void SwallowInside()
    {
        try
        {
            throw new FormatException("swallowed inside a callee");
        }
        catch (FormatException)
        {
        }
    }

    static void CalleeCatchesBeforeRethrow()
    {
        try
        {
            try
            {
                throw new InvalidOperationException("A");
            }
            catch (InvalidOperationException)
            {
                SwallowInside();
                throw;
            }
            finally
            {
                Console.WriteLine("inner finally");
            }
        }
        finally
        {
            Console.WriteLine("outer finally");
        }
    }

    static void NestedCatchBeforeRethrow()
    {
        try
        {
            throw new ArgumentException("outer exception");
        }
        catch (ArgumentException)
        {
            try
            {
                throw new NotSupportedException("inner exception");
            }
            catch (NotSupportedException)
            {
            }
            throw;
        }
    }

    static bool Accept(Exception exception)
    {
        Console.WriteLine("filter sees " + exception.Message);
        return true;
    }

    static void RethrowFromFilteredCatch()
    {
        try
        {
            throw new IndexOutOfRangeException("filtered");
        }
        catch (Exception exception) when (Accept(exception))
        {
            throw;
        }
    }

    static void ThrowInsideCatch()
    {
        try
        {
            throw new InvalidCastException("first");
        }
        catch (InvalidCastException)
        {
            try
            {
                throw new OverflowException("second");
            }
            catch (OverflowException)
            {
                throw;
            }
        }
    }

    static void Run(string label, Action action)
    {
        try
        {
            action();
            Console.WriteLine(label + ": no exception");
        }
        catch (Exception exception)
        {
            Console.WriteLine(label + ": " + exception.GetType().Name + " " + exception.Message);
        }
    }

    static int Main()
    {
        Run("callee catches before throw;", CalleeCatchesBeforeRethrow);
        Run("nested catch before throw;", NestedCatchBeforeRethrow);
        Run("throw; in a filtered catch", RethrowFromFilteredCatch);
        Run("throw; of an exception raised inside a catch", ThrowInsideCatch);

        Exception original = new Exception("identity");
        try
        {
            try
            {
                throw original;
            }
            catch (Exception)
            {
                throw;
            }
        }
        catch (Exception caught)
        {
            Console.WriteLine("same object after throw;: " + object.ReferenceEquals(caught, original));
        }
        return 0;
    }
}
