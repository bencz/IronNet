using System;

// Exception clauses on IronIR (docs/design/ironir.md, section 9): catch, filters, finally, leave, rethrow, the two
// passes of I.12.4.2.5, nested dispatches, and exceptions that cross frames of the old interpreter. The methods named
// Old* create delegates, which IronIR does not translate yet, so they run on the old interpreter.
class IrExceptionTest
{
    class FirstException : Exception
    {
        public FirstException(string message) : base(message)
        {
        }
    }

    class SecondException : FirstException
    {
        public SecondException(string message) : base(message)
        {
        }
    }

    class ValueException<T> : Exception
    {
        public T Value;

        public ValueException(T value) : base("value")
        {
            Value = value;
        }
    }

    struct Pair
    {
        public int A;
        public long B;
    }

    class Throwing
    {
        public int Field;

        public Throwing(int value)
        {
            if (value < 0)
            {
                throw new ArgumentOutOfRangeException("value", "negative");
            }
            Field = value;
        }
    }

    static class FailingInit
    {
        public static int Value = Fail();

        static int Fail()
        {
            throw new FirstException("from a type initializer");
        }
    }

    static int counter;

    static void Log(string text)
    {
        Console.WriteLine(text);
    }

    static bool Note(string text, bool result)
    {
        Log(text);
        return result;
    }

    static string CatchOrder(int which)
    {
        try
        {
            if (which == 0)
            {
                throw new SecondException("second");
            }
            if (which == 1)
            {
                throw new FirstException("first");
            }
            if (which == 2)
            {
                throw new InvalidOperationException("other");
            }
            return "none";
        }
        catch (SecondException e)
        {
            return "Second:" + e.Message;
        }
        catch (FirstException e)
        {
            return "First:" + e.Message;
        }
        catch (Exception e)
        {
            return "Exception:" + e.Message;
        }
    }

    static int LeaveThroughFinallies(bool early)
    {
        int result = 0;

        try
        {
            try
            {
                result = 1;
                if (early)
                {
                    return result;
                }
                result = 2;
            }
            finally
            {
                Log("inner finally");
                result += 10;
            }
        }
        finally
        {
            Log("outer finally");
            result += 100;
        }
        return result;
    }

    static void Thrower(int depth)
    {
        try
        {
            if (depth == 0)
            {
                throw new FirstException("deep");
            }
            Thrower(depth - 1);
        }
        finally
        {
            Log("finally at depth " + depth);
        }
    }

    static void CatchThroughFrames()
    {
        try
        {
            Thrower(2);
        }
        catch (FirstException e)
        {
            Log("caught " + e.Message);
        }
    }

    static void InnerWithFinally()
    {
        try
        {
            throw new FirstException("two passes");
        }
        finally
        {
            Log("inner finally runs in pass 2");
        }
    }

    static void TwoPasses()
    {
        try
        {
            InnerWithFinally();
        }
        catch (FirstException e) when (Note("outer filter runs in pass 1", true))
        {
            Log("handler: " + e.Message);
        }
    }

    static void Level2()
    {
        try
        {
            throw new FirstException("three frames");
        }
        finally
        {
            Log("level 2 finally");
        }
    }

    static void Level1()
    {
        try
        {
            Level2();
        }
        catch (SecondException)
        {
            Log("not reached");
        }
        finally
        {
            Log("level 1 finally");
        }
    }

    static void Level0()
    {
        try
        {
            Level1();
        }
        catch (FirstException e) when (Note("level 0 filter", true))
        {
            Log("level 0 handler: " + e.Message);
        }
    }

    static void FilterRejects()
    {
        try
        {
            throw new FirstException("rejected");
        }
        catch (FirstException) when (Note("filter says no", false))
        {
            Log("not reached");
        }
        catch (Exception e)
        {
            Log("next clause: " + e.Message);
        }
    }

    static bool ThrowingFilter(Exception e)
    {
        throw new InvalidOperationException("inside a filter");
    }

    static void FilterThrows()
    {
        try
        {
            throw new FirstException("original");
        }
        catch (Exception e) when (ThrowingFilter(e))
        {
            Log("not reached");
        }
        catch (Exception e)
        {
            Log("after a throwing filter: " + e.Message);
        }
    }

    static bool CatchingFilter(Exception e)
    {
        try
        {
            throw new SecondException("caught in a filter");
        }
        catch (SecondException inner)
        {
            Log("filter caught " + inner.Message);
        }
        return e.Message == "outer";
    }

    static void FilterWithInnerCatch()
    {
        try
        {
            throw new FirstException("outer");
        }
        catch (Exception e) when (CatchingFilter(e))
        {
            Log("handled " + e.Message);
        }
    }

    static bool FilterCalleeFinally()
    {
        try
        {
            throw new InvalidOperationException("swallowed");
        }
        finally
        {
            Log("finally of a filter's callee");
        }
    }

    static void FilterWithThrowingCallee()
    {
        try
        {
            throw new FirstException("kept");
        }
        catch (Exception) when (FilterCalleeFinally())
        {
            Log("not reached");
        }
        catch (Exception e)
        {
            Log("next after the filter: " + e.Message);
        }
    }

    static int Combine(int a, int b)
    {
        return a * 10 + b;
    }

    static int FilterLocals()
    {
        int seen = 0;

        try
        {
            throw new FirstException("locals");
        }
        catch (FirstException e) when ((seen = Combine(e.Message.Length, 7)) > 0)
        {
            seen += 1000;
        }
        return seen;
    }

    static void Rethrow()
    {
        FirstException original = new FirstException("again");

        try
        {
            try
            {
                throw original;
            }
            catch (FirstException)
            {
                Log("rethrowing");
                throw;
            }
        }
        catch (FirstException e)
        {
            Log("same object: " + ((object)e == (object)original));
        }
    }

    static void RethrowAfterInnerCatch()
    {
        try
        {
            try
            {
                throw new FirstException("outer exception");
            }
            catch (FirstException)
            {
                try
                {
                    throw new InvalidOperationException("inner exception");
                }
                catch (InvalidOperationException e)
                {
                    Log("inner caught " + e.Message);
                }
                throw;
            }
        }
        catch (Exception e)
        {
            Log("rethrown " + e.Message);
        }
    }

    static void ReplaceInFinally()
    {
        try
        {
            try
            {
                throw new FirstException("lost");
            }
            finally
            {
                throw new SecondException("replacement");
            }
        }
        catch (FirstException e)
        {
            Log("caught " + e.Message);
        }
    }

    static void InnerFinallyThrows()
    {
        try
        {
            throw new FirstException("abandoned");
        }
        finally
        {
            throw new SecondException("replaces it");
        }
    }

    static void AbandonAcrossFrames()
    {
        try
        {
            try
            {
                InnerFinallyThrows();
            }
            finally
            {
                Log("outer finally runs once");
            }
        }
        catch (FirstException e) when (Note("filter sees " + e.Message, true))
        {
            Log("caught " + e.Message);
        }
    }

    static void CatchInsideFinally()
    {
        try
        {
            try
            {
                throw new FirstException("continues");
            }
            finally
            {
                try
                {
                    throw new SecondException("inside the finally");
                }
                catch (SecondException e)
                {
                    Log("finally caught " + e.Message);
                }
            }
        }
        catch (FirstException e)
        {
            Log("outer caught " + e.Message);
        }
    }

    static void SwallowInCallee()
    {
        try
        {
            throw new InvalidOperationException("in a callee of a finally");
        }
        catch (InvalidOperationException e)
        {
            Log("callee caught " + e.Message);
        }
    }

    static void FinallyCallsCatchingMethod()
    {
        try
        {
            try
            {
                throw new FirstException("still in flight");
            }
            finally
            {
                SwallowInCallee();
            }
        }
        catch (FirstException e)
        {
            Log("then caught " + e.Message);
        }
    }

    static void ThrowFromFinallyOnLeave()
    {
        try
        {
            try
            {
                Log("try body");
            }
            finally
            {
                throw new FirstException("from a finally on leave");
            }
        }
        catch (FirstException e)
        {
            Log("caught " + e.Message);
        }
    }

    static int LoopFinally()
    {
        int total = 0;

        for (int i = 0; i < 5; i++)
        {
            try
            {
                if (i == 1)
                {
                    continue;
                }
                if (i == 3)
                {
                    break;
                }
                total += i;
            }
            finally
            {
                total += 100;
            }
        }
        return total;
    }

    static int Faults(int[] array, object nothing, int zero)
    {
        int caught = 0;

        try
        {
            array[5] = 1;
        }
        catch (IndexOutOfRangeException)
        {
            caught++;
        }
        try
        {
            Log(nothing.ToString());
        }
        catch (NullReferenceException)
        {
            caught += 10;
        }
        try
        {
            zero = 10 / zero;
        }
        catch (DivideByZeroException)
        {
            caught += 100;
        }
        try
        {
            Log((string)(object)array);
        }
        catch (InvalidCastException)
        {
            caught += 1000;
        }
        try
        {
            int big = int.MaxValue - array.Length;

            big = checked(big + array.Length + 1);
            Log("big " + big);
        }
        catch (OverflowException)
        {
            caught += 10000;
        }
        return caught;
    }

    static T CatchGeneric<T>(T value)
    {
        try
        {
            throw new ValueException<T>(value);
        }
        catch (ValueException<T> e)
        {
            return e.Value;
        }
    }

    static long StructAcrossCatch()
    {
        Pair pair;

        pair.A = 3;
        pair.B = 4;
        try
        {
            pair.A = 5;
            throw new FirstException("struct");
        }
        catch (FirstException)
        {
            pair.B += pair.A;
        }
        return pair.A + pair.B;
    }

    static int Deep(int n)
    {
        try
        {
            if (n == 0)
            {
                throw new FirstException("bottom");
            }
            return Deep(n - 1) + 1;
        }
        finally
        {
            counter++;
        }
    }

    static void DeepUnwind()
    {
        counter = 0;
        try
        {
            Deep(1000);
        }
        catch (FirstException e)
        {
            Log("unwound " + counter + " frames to " + e.Message);
        }
    }

    static int Recurse(int n)
    {
        return n == 0 ? 0 : Recurse(n - 1) + 1;
    }

    static void FilterOverDeepStack()
    {
        int seen = -1;

        counter = 0;
        try
        {
            Deep(3000);
        }
        catch (FirstException) when ((seen = counter) == 0 && Recurse(2000) == 2000)
        {
            Log("filter saw " + seen + " finallies, handler sees " + counter);
        }
    }

    static void ConstructorThrows()
    {
        try
        {
            Throwing value = new Throwing(-1);

            Log("not reached " + value.Field);
        }
        catch (ArgumentOutOfRangeException e)
        {
            Log("constructor threw for " + e.ParamName);
        }
    }

    static void TypeInitializerThrows()
    {
        for (int attempt = 0; attempt < 2; attempt++)
        {
            try
            {
                Log("value " + FailingInit.Value);
            }
            catch (TypeInitializationException e)
            {
                Log("type initializer: " + e.InnerException.Message);
            }
        }
    }

    static string CatchAll()
    {
        try
        {
            throw new FirstException("anything");
        }
        catch
        {
            return "caught by a catch-all";
        }
    }

    static int NestedHandlers(int mode)
    {
        int trace = 0;

        try
        {
            try
            {
                trace = trace * 10 + 1;
                if (mode == 1)
                {
                    throw new FirstException("one");
                }
            }
            catch (FirstException)
            {
                trace = trace * 10 + 2;
                if (mode == 1)
                {
                    throw new SecondException("two");
                }
            }
            finally
            {
                trace = trace * 10 + 3;
            }
        }
        catch (SecondException)
        {
            trace = trace * 10 + 4;
        }
        finally
        {
            trace = trace * 10 + 5;
        }
        return trace;
    }

    static void IrThrows()
    {
        throw new SecondException("through the old interpreter");
    }

    static void OldCallThroughDelegate()
    {
        Action action = IrThrows;

        action();
    }

    static void CatchAcrossEngines()
    {
        try
        {
            OldCallThroughDelegate();
        }
        catch (FirstException e)
        {
            Log("caught " + e.Message);
        }
        finally
        {
            Log("finally after the old frames");
        }
    }

    static void IrFinallyThrows()
    {
        try
        {
            throw new FirstException("leaves IronIR");
        }
        finally
        {
            Log("IronIR finally before the old handler");
        }
    }

    static void OldCatches()
    {
        Action action = IrFinallyThrows;

        try
        {
            action();
        }
        catch (FirstException e)
        {
            Log("old frame caught " + e.Message);
        }
    }

    static void Main()
    {
        Log(CatchOrder(0));
        Log(CatchOrder(1));
        Log(CatchOrder(2));
        Log(CatchOrder(3));
        Log("leave early " + LeaveThroughFinallies(true));
        Log("leave late " + LeaveThroughFinallies(false));
        CatchThroughFrames();
        TwoPasses();
        Level0();
        FilterRejects();
        FilterThrows();
        FilterWithInnerCatch();
        FilterWithThrowingCallee();
        Log("filter locals " + FilterLocals());
        Rethrow();
        RethrowAfterInnerCatch();
        ReplaceInFinally();
        AbandonAcrossFrames();
        CatchInsideFinally();
        FinallyCallsCatchingMethod();
        ThrowFromFinallyOnLeave();
        Log("loop " + LoopFinally());
        Log("faults " + Faults(new int[2], null, 0));
        Log("generic " + CatchGeneric(42) + " " + CatchGeneric("text"));
        Log("struct " + StructAcrossCatch());
        DeepUnwind();
        FilterOverDeepStack();
        ConstructorThrows();
        TypeInitializerThrows();
        Log(CatchAll());
        Log("nested " + NestedHandlers(0) + " " + NestedHandlers(1));
        CatchAcrossEngines();
        OldCatches();
        Log("done");
    }
}
