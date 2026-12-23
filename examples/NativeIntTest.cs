using System;
using System.Globalization;

// IntPtr and UIntPtr against .NET: negative values stay signed through ToString (every overload and format), ToInt32,
// ToInt64, the conversions, CompareTo and GetHashCode, with the same output on 32- and 64-bit targets (a 32-bit
// IntPtr hashes as its Int32 value, which the program checks only there).
class NativeIntTest
{
    static void Main()
    {
        CultureInfo.CurrentCulture = CultureInfo.InvariantCulture;
        foreach (int value in new[] { -2500, -1, 0, 1, int.MaxValue, int.MinValue })
        {
            IntPtr pointer = new IntPtr(value);
            Console.WriteLine(pointer + " " + pointer.ToString("D") + " " + pointer.ToString(CultureInfo.InvariantCulture) + " " + pointer.ToString("N0", CultureInfo.InvariantCulture) + " " +
                              pointer.ToInt32() + " " + pointer.ToInt64() + " " + (int)pointer + " " + (long)pointer + " " + pointer.CompareTo(IntPtr.Zero) + " " +
                              pointer.CompareTo(new IntPtr(-1)) + " " + (pointer.GetHashCode() == value.GetHashCode() || IntPtr.Size == 8));
        }
        UIntPtr unsigned = new UIntPtr(uint.MaxValue);
        Console.WriteLine(unsigned + " " + unsigned.ToUInt32() + " " + unsigned.ToUInt64() + " " + unsigned.ToString("D") + " " + unsigned.CompareTo(UIntPtr.Zero) + " " +
                          (unsigned.GetHashCode() == uint.MaxValue.GetHashCode()));
    }
}
