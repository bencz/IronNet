using System;

// The arithmetic, comparison, conversion and branch rules of Partition III as IronIR runs them: every method but Main
// is static over numbers, so IronIR translates it (docs/design/ironir.md, migration step 2; tests/test_ir_check.c
// checks that it does). Covers wrapping and checked arithmetic, division and remainder faults (int.MinValue % -1
// throws OverflowException), masked shift counts, saturating float-to-integer conversions, checked conversions,
// comparisons and branches with NaN, switch, small integers as arguments, locals and returns, and native ints.
class IrNumericTest
{
    static int AddWrap(int a, int b) { return a + b; }
    static long MulWrap(long a, long b) { return a * b; }
    static int Neg(int a) { return -a; }
    static int Div(int a, int b) { return a / b; }
    static int Rem(int a, int b) { return a % b; }
    static long DivL(long a, long b) { return a / b; }
    static long RemL(long a, long b) { return a % b; }
    static uint DivU(uint a, uint b) { return a / b; }
    static ulong RemUL(ulong a, ulong b) { return a % b; }
    static int Shl(int a, int n) { return a << n; }
    static int Shr(int a, int n) { return a >> n; }
    static uint ShrU(uint a, int n) { return a >> n; }
    static long ShlL(long a, int n) { return a << n; }
    static long ShrL(long a, int n) { return a >> n; }
    static int AddChecked(int a, int b) { return checked(a + b); }
    static uint SubCheckedU(uint a, uint b) { return checked(a - b); }
    static long MulChecked(long a, long b) { return checked(a * b); }
    static ulong MulCheckedU(ulong a, ulong b) { return checked(a * b); }
    static int ToInt(double d) { return (int)d; }
    static uint ToUInt(double d) { return (uint)d; }
    static long ToLong(double d) { return (long)d; }
    static ulong ToULong(double d) { return (ulong)d; }
    static sbyte ToSByte(double d) { return (sbyte)d; }
    static byte ToByte(double d) { return (byte)d; }
    static ushort ToUShort(double d) { return (ushort)d; }
    static short ToShortF(float f) { return (short)f; }
    static int CheckedToInt(double d) { return checked((int)d); }
    static byte CheckedToByte(int i) { return checked((byte)i); }
    static uint CheckedToUInt(long l) { return checked((uint)l); }
    static int CheckedULongToInt(ulong u) { return checked((int)u); }
    static double ULongToDouble(ulong u) { return u; }
    static float UIntToFloat(uint u) { return u; }
    static float LongToFloat(long l) { return l; }
    static sbyte Trunc8(int x) { return (sbyte)x; }
    static char Trunc16(int x) { return (char)x; }
    static float FloatMath(float a, float b) { return a * b + a / b; }
    static double Mixed(float a, double b) { return a + b; }
    static double RemD(double a, double b) { return a % b; }
    static float RemF(float a, float b) { return a % b; }

    static int Compare(double a, double b)
    {
        int bits = 0;
        if (a < b) bits |= 1;
        if (a > b) bits |= 2;
        if (a <= b) bits |= 4;
        if (a >= b) bits |= 8;
        if (a == b) bits |= 16;
        if (a != b) bits |= 32;
        if (!(a < b)) bits |= 64;
        if (!(a >= b)) bits |= 128;
        return bits;
    }

    static int CompareU(uint a, uint b)
    {
        return (a < b ? 1 : 0) | (a > b ? 2 : 0) | (a <= b ? 4 : 0) | (a >= b ? 8 : 0);
    }

    static bool Less(long a, long b) { return a < b; }
    static bool Equal(float a, float b) { return a == b; }

    static int Classify(int x)
    {
        switch (x)
        {
            case 0: return 10;
            case 1: return 11;
            case 2: return 12;
            case 5: return 15;
            default: return -1;
        }
    }

    static byte AddBytes(byte a, byte b) { return (byte)(a + b); }
    static short Widen(sbyte a, short b, char c, bool d) { return (short)(a + b + c + (d ? 1 : 0)); }

    static int SmallLocals(int x)
    {
        byte b = (byte)x;
        sbyte s = (sbyte)x;
        ushort u = (ushort)x;
        bool flag = x > 100;
        int r = b + s + u;
        return flag ? r : -r;
    }

    static nint NativeArith(nint a, int b) { return a * b + (a >> 1); }
    static nuint NativeUnsigned(nuint a, nuint b) { return a / b; }
    static long FromNative(nint a) { return a; }
    static int SumTo(int n)
    {
        int s = 0;
        for (int i = 1; i <= n; i++)
        {
            s += i;
        }
        return s;
    }

    static long Collatz(long n)
    {
        long steps = 0;
        while (n != 1)
        {
            n = (n & 1) == 0 ? n / 2 : 3 * n + 1;
            steps++;
        }
        return steps;
    }

    static void Main()
    {
        Console.WriteLine("wrap " + AddWrap(int.MaxValue, 1) + " " + MulWrap(long.MaxValue, 3) + " " + Neg(int.MinValue));
        Console.WriteLine("div " + Div(-7, 2) + " " + Rem(-7, 2) + " " + DivL(long.MinValue, 2) + " " + RemL(-9, 4) + " " + DivU(4000000000u, 3) +
                          " " + RemUL(ulong.MaxValue, 10));
        try { Console.WriteLine(Div(1, 0)); } catch (DivideByZeroException e) { Console.WriteLine("div0 " + e.Message); }
        try { Console.WriteLine(Div(int.MinValue, -1)); } catch (OverflowException e) { Console.WriteLine("divmin " + e.Message); }
        try { Console.WriteLine(Rem(int.MinValue, -1)); } catch (OverflowException e) { Console.WriteLine("remmin " + e.Message); }
        try { Console.WriteLine(RemL(long.MinValue, -1)); } catch (OverflowException e) { Console.WriteLine("remlmin " + e.Message); }
        try { Console.WriteLine(RemUL(1, 0)); } catch (DivideByZeroException e) { Console.WriteLine("remul0 " + e.Message); }
        Console.WriteLine("rem-1 " + Rem(7, -1) + " " + RemL(-7, -1) + " " + Div(7, -1));
        Console.WriteLine("shift " + Shl(1, 33) + " " + Shr(-16, 2) + " " + Shr(-1, 31) + " " + ShrU(0x80000000u, 31) + " " + ShlL(1, 65) + " " +
                          ShrL(long.MinValue, 63) + " " + Shl(3, -1));
        try { Console.WriteLine(AddChecked(int.MaxValue, 1)); } catch (OverflowException) { Console.WriteLine("add.ovf"); }
        Console.WriteLine("checked " + AddChecked(-5, 3) + " " + SubCheckedU(5, 3) + " " + MulChecked(-3037000499, 3037000499) + " " + MulCheckedU(4294967296, 4294967295));
        try { Console.WriteLine(SubCheckedU(3, 5)); } catch (OverflowException) { Console.WriteLine("sub.ovf.un"); }
        try { Console.WriteLine(MulChecked(long.MinValue, -1)); } catch (OverflowException) { Console.WriteLine("mul.ovf"); }
        try { Console.WriteLine(MulCheckedU(4294967296, 4294967296)); } catch (OverflowException) { Console.WriteLine("mul.ovf.un"); }
        Console.WriteLine("toint " + ToInt(double.NaN) + " " + ToInt(1e20) + " " + ToInt(-1e20) + " " + ToInt(-2.9) + " " + ToInt(2147483647.5));
        Console.WriteLine("touint " + ToUInt(-5.0) + " " + ToUInt(5e9) + " " + ToUInt(4294967295.9));
        Console.WriteLine("tolong " + ToLong(double.NaN) + " " + ToLong(1e30) + " " + ToLong(-1e30) + " " + ToULong(-1e20) + " " + ToULong(1e30) + " " +
                          ToULong(1e19));
        Console.WriteLine("small " + ToSByte(1000.0) + " " + ToByte(1e10) + " " + ToUShort(3e9) + " " + ToByte(-1.0) + " " + ToShortF(float.PositiveInfinity) +
                          " " + ToSByte(double.NaN));
        try { Console.WriteLine(CheckedToInt(double.NaN)); } catch (OverflowException) { Console.WriteLine("conv.ovf NaN"); }
        try { Console.WriteLine(CheckedToInt(2147483648.0)); } catch (OverflowException) { Console.WriteLine("conv.ovf 2^31"); }
        Console.WriteLine("convovf " + CheckedToInt(-2147483648.9) + " " + CheckedToByte(255) + " " + CheckedToUInt(4294967295) + " " + CheckedULongToInt(5));
        try { Console.WriteLine(CheckedToByte(-1)); } catch (OverflowException) { Console.WriteLine("conv.ovf.u1"); }
        try { Console.WriteLine(CheckedToUInt(-1)); } catch (OverflowException) { Console.WriteLine("conv.ovf.u4"); }
        try { Console.WriteLine(CheckedULongToInt(ulong.MaxValue)); } catch (OverflowException) { Console.WriteLine("conv.ovf.i4.un"); }
        Console.WriteLine("toreal " + ULongToDouble(ulong.MaxValue) + " " + UIntToFloat(uint.MaxValue) + " " + LongToFloat(long.MinValue));
        Console.WriteLine("trunc " + Trunc8(200) + " " + (int)Trunc16(-1) + " " + (int)Trunc16(65601));
        Console.WriteLine("float " + FloatMath(0.1f, 3f) + " " + Mixed(0.1f, 0.2) + " " + RemD(-7.5, 2) + " " + RemF(7.5f, -2f) + " " + RemD(1, 0));
        Console.WriteLine("cmp " + Compare(1, 2) + " " + Compare(2, 1) + " " + Compare(1, 1) + " " + Compare(double.NaN, 1) + " " + Compare(1, double.NaN));
        Console.WriteLine("cmpu " + CompareU(1, 0xFFFFFFFFu) + " " + CompareU(0xFFFFFFFFu, 1) + " " + Less(-1, 0) + " " + Equal(float.NaN, float.NaN));
        Console.WriteLine("switch " + Classify(0) + " " + Classify(2) + " " + Classify(3) + " " + Classify(5) + " " + Classify(-1) + " " + Classify(100));
        Console.WriteLine("smallargs " + AddBytes(200, 100) + " " + Widen(-128, 1000, 'A', true) + " " + SmallLocals(300) + " " + SmallLocals(-1));
        Console.WriteLine("native " + (long)NativeArith(1000, -3) + " " + (ulong)NativeUnsigned(100, 7) + " " + FromNative(-5));
        Console.WriteLine("loops " + SumTo(1000) + " " + Collatz(27));
    }
}
