using System;
using System.Runtime.InteropServices;

class BoxedNativeIntTest
{
    static IntPtr s_zero = IntPtr.Zero;
    static UIntPtr s_unsignedZero = UIntPtr.Zero;
    static IntPtr s_five = (IntPtr)5;

    static string Describe<T>(T value) where T : IComparable<T>, IEquatable<T>, IFormattable
    {
        return value.ToString() + " " + value.CompareTo(value) + " " + value.Equals(value) + " " + value.ToString(null, null) + " " +
               value.GetHashCode();
    }

    // The hash code and the hexadecimal form of a negative native int depend on the word size, so only nonnegative values
    // print them.
    static void Show(string label, object boxed)
    {
        try
        {
            Console.WriteLine(label + " object: " + boxed.ToString() + " " + boxed.Equals(boxed));
            Console.WriteLine(label + " IComparable: " + ((IComparable)boxed).CompareTo(boxed));
            Console.WriteLine(label + " IFormattable: " + ((IFormattable)boxed).ToString(null, null));
            Console.WriteLine(boxed);
        }
        catch (Exception e)
        {
            Console.WriteLine(label + " threw " + e.GetType().Name);
        }
    }

    static void Main()
    {
        Show("IntPtr.Zero", IntPtr.Zero);
        Show("IntPtr field zero", s_zero);
        Show("IntPtr field five", s_five);
        Show("IntPtr minus one", (IntPtr)(-1));
        Show("UIntPtr.Zero", UIntPtr.Zero);
        Show("UIntPtr field zero", s_unsignedZero);
        Show("UIntPtr seven", (UIntPtr)7u);

        IntPtr zero = IntPtr.Zero;
        UIntPtr unsignedZero = UIntPtr.Zero;
        IntPtr nine = (IntPtr)9;
        Console.WriteLine("IEquatable IntPtr zero: " + ((IEquatable<IntPtr>)zero).Equals(zero) + " " + ((IEquatable<IntPtr>)zero).Equals(nine));
        Console.WriteLine("IEquatable UIntPtr zero: " + ((IEquatable<UIntPtr>)unsignedZero).Equals(unsignedZero));
        Console.WriteLine("IComparable<IntPtr>: " + ((IComparable<IntPtr>)zero).CompareTo(nine) + " " + ((IComparable<IntPtr>)nine).CompareTo(zero));
        Console.WriteLine("IFormattable direct: " + ((IFormattable)IntPtr.Zero).ToString(null, null) + " " + ((IFormattable)UIntPtr.Zero).ToString(null, null));
        Console.WriteLine("constrained IntPtr: " + Describe(zero) + " | " + Describe(nine));
        Console.WriteLine("constrained UIntPtr: " + Describe(unsignedZero) + " | " + Describe((UIntPtr)3u));
        Console.WriteLine(GCHandle.ToIntPtr(default(GCHandle)));
        Console.WriteLine((object)UIntPtr.Zero);
        Console.WriteLine("hash and hex: " + ((object)IntPtr.Zero).GetHashCode() + " " + ((object)nine).GetHashCode() + " " +
                          ((object)UIntPtr.Zero).GetHashCode() + " " + ((IFormattable)nine).ToString("X4", null) + " " +
                          ((IFormattable)(UIntPtr)255u).ToString("x", null));
        object boxed = zero;
        Console.WriteLine("unbox: " + (IntPtr)boxed + " " + ((IntPtr)boxed == IntPtr.Zero) + " " + (boxed is IntPtr) + " " + (boxed is UIntPtr));
    }
}
