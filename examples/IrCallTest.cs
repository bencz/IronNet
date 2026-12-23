using System;

// Calls between methods IronIR translates (static methods over numbers) and calls across engines: deep recursion
// across frame-stack chunks (100,000 frames, a depth .NET reaches on its main thread), arguments of every numeric
// kind, small integers narrowed by the callee, calls to internal calls and to methods the old interpreter runs (one
// with exception clauses), which call back into translated code, exceptions crossing translated frames, and the type
// initializer a static call from translated code runs.
// A type without beforefieldinit: a call from translated code runs its initializer first (I.8.9.5).
class InitOwner
{
    static InitOwner()
    {
        Console.WriteLine("InitOwner.cctor");
    }

    public static int Twice(int x) { return 2 * x; }
}

class IrCallTest
{
    static int Depth(int n) { return n == 0 ? 0 : 1 + Depth(n - 1); }

    static long DeepSum(long n, int pad1, int pad2, double pad3)
    {
        if (n == 0)
        {
            return pad1 + pad2 + (long)pad3;
        }
        return n + DeepSum(n - 1, pad1, pad2, pad3);
    }

    static bool IsEven(int n) { return n == 0 ? true : IsOdd(n - 1); }
    static bool IsOdd(int n) { return n == 0 ? false : IsEven(n - 1); }

    static double Mix(int a, long b, float c, double d, byte e, sbyte f, short g, ushort h, char i, bool j, nint k)
    {
        return a + b + c + d + e + f + g + h + i + (j ? 1000 : 0) + k;
    }

    static int Truncate(byte b) { return b; }
    static int Passes(int x) { return Truncate((byte)x); }

    static int ManyLocals(int x)
    {
        int a0 = x, a1 = a0 + 1, a2 = a1 + 1, a3 = a2 + 1, a4 = a3 + 1, a5 = a4 + 1, a6 = a5 + 1, a7 = a6 + 1, a8 = a7 + 1, a9 = a8 + 1;
        long b0 = a9, b1 = b0 * 2, b2 = b1 * 2, b3 = b2 * 2, b4 = b3 * 2, b5 = b4 * 2, b6 = b5 * 2, b7 = b6 * 2, b8 = b7 * 2, b9 = b8 * 2;
        double c0 = b9, c1 = c0 / 2, c2 = c1 / 2, c3 = c2 / 2, c4 = c3 / 2, c5 = c4 / 2, c6 = c5 / 2, c7 = c6 / 2, c8 = c7 / 2, c9 = c8 / 2;
        return a0 + a9 + (int)b9 + (int)c9 + (int)(c0 + c1 + c2 + c3 + c4 + c5 + c6 + c7 + c8) + (int)(b1 + b2 + b3 + b4 + b5 + b6 + b7 + b8) +
               a1 + a2 + a3 + a4 + a5 + a6 + a7 + a8;
    }

    static int UsesInternalCalls(int x, double y)
    {
        return Math.Abs(x) + (int)Math.Sqrt(y) + Math.Max(x, 3);
    }

    // Runs on the old interpreter (it has exception clauses; the Old prefix exempts it from tests/test_ir_check.c) and calls
    // translated code.
    static int OldGuarded(int x)
    {
        try
        {
            return Twice(x) + Divide(100, x);
        }
        catch (DivideByZeroException)
        {
            return -1;
        }
    }

    static int Twice(int x) { return 2 * x; }
    static int Divide(int a, int b) { return a / b; }
    static int CallsGuarded(int x) { return OldGuarded(x) + 1; }
    static int Thrower(int x) { return Divide(x, x - x) + 1; }
    static int ThroughFrames(int depth, int x) { return depth == 0 ? Thrower(x) : ThroughFrames(depth - 1, x) + 1; }

    static int CallsInitOwner(int x) { return InitOwner.Twice(x) + InitOwner.Twice(x + 1); }

    static void Main()
    {
        Console.WriteLine("depth " + Depth(100000));
        Console.WriteLine("deepsum " + DeepSum(20000, 1, 2, 3.5));
        Console.WriteLine("mutual " + IsEven(10001) + " " + IsOdd(7));
        Console.WriteLine("mix " + Mix(1, 2, 0.5f, 0.25, 200, -100, -30000, 60000, 'z', true, -7));
        Console.WriteLine("narrow " + Passes(511) + " " + Passes(-1));
        Console.WriteLine("locals " + ManyLocals(3));
        Console.WriteLine("icalls " + UsesInternalCalls(-5, 17.0));
        Console.WriteLine("engines " + CallsGuarded(5) + " " + CallsGuarded(0));
        Console.WriteLine("before init");
        Console.WriteLine("init " + CallsInitOwner(3) + " " + CallsInitOwner(4));
        try
        {
            Console.WriteLine(ThroughFrames(50, 7));
        }
        catch (DivideByZeroException e)
        {
            Console.WriteLine("through " + e.Message);
        }
    }
}
