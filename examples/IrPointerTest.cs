using System;
using System.Threading;

class Holder
{
    public int Count;
    public long Total;
    public double Ratio;
    public byte Small;
    public short Signed;
    public string Name;
    public Holder Next;
}

class IrPointerTest
{
    static int s_counter;
    static string s_label = "start";
    static long s_wide;

    static void Increment(ref int value) { value++; }
    static void AddWide(ref long value, long amount) { value += amount; }
    static void Scale(ref double value, double factor) { value *= factor; }
    static void Flip(ref bool value) { value = !value; }
    static void Bump(ref byte value) { value = (byte)(value + 200); }
    static void Negate(ref short value) { value = (short)-value; }
    static void Rename(ref string value, string suffix) { value = value + suffix; }
    static void Split(int value, out int high, out int low) { high = value >> 16; low = value & 0xFFFF; }
    static bool TryHalf(int value, out int half)
    {
        if ((value & 1) != 0)
        {
            half = 0;
            return false;
        }
        half = value / 2;
        return true;
    }
    static ref int Pick(int[] values, int index) { return ref values[index]; }
    static ref int Larger(ref int a, ref int b) { if (a >= b) { return ref a; } return ref b; }
    static void Swap<T>(ref T a, ref T b) { T t = a; a = b; b = t; }
    static void SwapObjects(ref object a, ref object b) { object t = a; a = b; b = t; }

    static string Locals()
    {
        int i = 5;
        long l = 1L << 40;
        double d = 1.5;
        bool flag = false;
        byte small = 100;
        short signed = 1234;
        string text = "a";
        Increment(ref i);
        Increment(ref i);
        AddWide(ref l, -1);
        Scale(ref d, 3);
        Flip(ref flag);
        Bump(ref small);
        Negate(ref signed);
        Rename(ref text, "b");
        int before = i;
        Increment(ref i);
        Split(0x12345678, out int high, out int low);
        bool even = TryHalf(42, out int half);
        bool odd = TryHalf(7, out int none);
        return i + " " + before + " " + l + " " + d + " " + flag + " " + small + " " + signed + " " + text + " " + high + " " + low + " " +
               even + " " + half + " " + odd + " " + none;
    }

    static string Arguments(int a, string b)
    {
        Increment(ref a);
        Rename(ref b, "!");
        return a + " " + b;
    }

    static string Fields(Holder h)
    {
        Increment(ref h.Count);
        AddWide(ref h.Total, 7);
        Scale(ref h.Ratio, 0.5);
        Bump(ref h.Small);
        Negate(ref h.Signed);
        Rename(ref h.Name, "?");
        Increment(ref h.Next.Count);
        Interlocked.Increment(ref h.Count);
        Interlocked.Add(ref h.Total, 100);
        return h.Count + " " + h.Total + " " + h.Ratio + " " + h.Small + " " + h.Signed + " " + h.Name + " " + h.Next.Count;
    }

    static string Statics()
    {
        Increment(ref s_counter);
        Increment(ref s_counter);
        Rename(ref s_label, "ed");
        AddWide(ref s_wide, 1L << 33);
        return s_counter + " " + s_label + " " + s_wide;
    }

    static string Elements()
    {
        int[] numbers = new int[5];
        numbers[0] = 3;
        numbers[1] = 1;
        numbers[2] = 4;
        numbers[3] = 1;
        numbers[4] = 5;
        string[] words = { "x", "y" };
        object[] objects = { "p", "q" };
        Increment(ref numbers[2]);
        Pick(numbers, 0) = 30;
        Pick(numbers, 4) += 10;
        ref int bigger = ref Larger(ref numbers[1], ref numbers[3]);
        bigger = 99;
        Swap(ref numbers[0], ref numbers[1]);
        Rename(ref words[1], "z");
        Swap(ref words[0], ref words[1]);
        SwapObjects(ref objects[0], ref objects[1]);
        return string.Join(",", numbers) + " " + string.Join(",", words) + " " + objects[0] + objects[1];
    }

    // Creating the delegates takes ldftn, which IronIR does not translate yet; the lambdas, which fault, run on it.
    static string OldFaults()
    {
        string result = "";
        Holder missing = null;
        int[] numbers = new int[2];
        object[] covariant = new string[1];
        result += OldTry(() => Increment(ref missing.Count)) + " ";
        result += OldTry(() => Increment(ref numbers[2])) + " ";
        result += OldTry(() => SwapObjects(ref covariant[0], ref covariant[0])) + " ";
        result += OldTry(() => { int[] nothing = null; Increment(ref nothing[0]); });
        return result;
    }

    static string OldTry(Action action)
    {
        try
        {
            action();
            return "ok";
        }
        catch (Exception e)
        {
            return e.GetType().Name;
        }
    }

    static string Pointers()
    {
        int x = 10;
        int y = 20;
        ref int r = ref x;
        r += 5;
        r = ref y;
        r *= 2;
        return x + " " + y;
    }

    static string Numbers()
    {
        int value = 42;
        long wide = -7;
        double real = 2.5;
        return value.ToString() + " " + wide.ToString() + " " + real.ToString() + " " + value.CompareTo(41) + " " + value.Equals(42) + " " +
               value.GetHashCode();
    }

    static void Main()
    {
        Console.WriteLine(Locals());
        Console.WriteLine(Arguments(1, "b"));
        Holder h = new Holder { Count = 1, Total = 2, Ratio = 3, Small = 100, Signed = -5, Name = "n", Next = new Holder() };
        Console.WriteLine(Fields(h));
        Console.WriteLine(Statics());
        Console.WriteLine(Elements());
        Console.WriteLine(OldFaults());
        Console.WriteLine(Pointers());
        Console.WriteLine(Numbers());
    }
}
