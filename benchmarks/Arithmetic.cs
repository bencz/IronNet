using System;

// Integer, long and floating-point loops in a nested frame, plus a switch inside the loop.
class Arithmetic
{
    static int IntLoop(int n)
    {
        int s = 0;
        for (int i = 0; i < n; i++)
        {
            s += i ^ (s >> 3);
        }
        return s;
    }

    static long LongLoop(int n)
    {
        long s = 0;
        for (long i = 0; i < n; i++)
        {
            s += i ^ (s >> 3);
        }
        return s;
    }

    static double DoubleLoop(int n)
    {
        double s = 0;
        for (int i = 0; i < n; i++)
        {
            s = s * 0.5 + i;
        }
        return s;
    }

    static int SwitchLoop(int n)
    {
        int s = 0;
        for (int i = 0; i < n; i++)
        {
            switch (i & 7)
            {
                case 0: s += 1; break;
                case 1: s ^= i; break;
                case 2: s -= 3; break;
                case 3: s += i >> 2; break;
                default: s++; break;
            }
        }
        return s;
    }

    static void Main(string[] args)
    {
        int scale = args.Length > 0 ? int.Parse(args[0]) : 1;
        Console.WriteLine("int " + IntLoop(2000000 * scale));
        Console.WriteLine("long " + LongLoop(1000000 * scale));
        Console.WriteLine("double " + DoubleLoop(1000000 * scale));
        Console.WriteLine("switch " + SwitchLoop(1000000 * scale));
    }
}
