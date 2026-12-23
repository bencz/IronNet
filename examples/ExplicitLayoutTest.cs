// Explicit layout (FieldLayout rows, II.22.16): overlapping fields share storage and sizes follow the largest offset
// plus field size. The overlapping fields have the same size, so the output does not depend on the byte order.
using System;
using System.Runtime.InteropServices;

[StructLayout(LayoutKind.Explicit)]
struct Overlay
{
    [FieldOffset(0)] public int Whole;
    [FieldOffset(0)] public uint Same;
    [FieldOffset(4)] public int Next;
}

[StructLayout(LayoutKind.Explicit, Size = 32)]
struct Sized
{
    [FieldOffset(8)] public long Value;
    [FieldOffset(20)] public int Tail;
}

struct Plain
{
    public int A;
    public long B;
}

[StructLayout(LayoutKind.Explicit)]
struct DoubleBits
{
    [FieldOffset(0)] public double Number;
    [FieldOffset(0)] public long Bits;
}

static class Program
{
    static unsafe void Main()
    {
        Overlay overlay = new Overlay();
        overlay.Whole = -2;
        overlay.Next = 7;
        Console.WriteLine(overlay.Same.ToString("X") + " " + overlay.Next);
        overlay.Same = 0x7F000000;
        Console.WriteLine(overlay.Whole.ToString("X"));
        Sized sized = new Sized();
        sized.Value = 5;
        sized.Tail = 6;
        Console.WriteLine(sizeof(Overlay) + " " + sizeof(Sized) + " " + sizeof(Plain) + " " + (sized.Value + sized.Tail));
        DoubleBits bits = new DoubleBits();
        bits.Number = 1.0;
        Console.WriteLine(bits.Bits.ToString("X"));
        Plain plain = new Plain();
        plain.A = 1;
        plain.B = 2;
        Console.WriteLine(plain.A + plain.B);
    }
}
