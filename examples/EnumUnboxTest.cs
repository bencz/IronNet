// unbox and unbox.any between an enum and its underlying type (I.8.7): a boxed enum unboxes as its underlying type, a
// boxed integer as an enum over it, and an enum as another enum with the same underlying type; a change of size or
// signedness, and Nullable<T> of another type than the box's, stay InvalidCastException.
using System;

enum E : byte { A = 3 }
enum F { B = -2 }
enum F2 { X = -2 }
enum G : long { C = 5 }
enum H : uint { D = 7 }

static class Program
{
    static void Show(string name, Func<object> unbox)
    {
        try
        {
            Console.WriteLine(name + ": " + unbox());
        }
        catch (InvalidCastException e)
        {
            Console.WriteLine(name + ": InvalidCastException: " + e.Message);
        }
    }

    static void Main()
    {
        object ea = E.A, fb = F.B, minusTwo = -2, byteThree = (byte)3, gc = G.C, hd = H.D, uintSeven = 7u, intOne = 1;
        Show("(byte)E.A", () => (byte)ea);
        Show("(int)F.B", () => (int)fb);
        Show("(F)-2", () => (F)minusTwo);
        Show("(E)(byte)3", () => (E)byteThree);
        Show("(long)G.C", () => (long)gc);
        Show("(H)7u", () => (H)uintSeven);
        Show("(F2)F.B", () => (F2)fb);
        Show("(uint)F.B", () => (uint)fb);
        Show("(sbyte)E.A", () => (sbyte)ea);
        Show("(int)G.C", () => (int)gc);
        Show("(int)H.D", () => (int)hd);
        Show("(H)1", () => (H)intOne);
        Show("(E)F.B", () => (E)fb);
        Show("(E?)(byte)3", () => (E?)byteThree);
        Show("(int?)F.B", () => (int?)fb);
        Show("(F?)F.B", () => (F?)fb);
        Show("E.A is byte", () => ea is byte);
        Show("(byte)3 is E", () => byteThree is E);
        Show("F.B is int", () => fb is int);
    }
}
