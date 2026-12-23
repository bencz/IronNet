using System;

// Float-to-integer conversions saturate as on .NET 9 and later on every platform: NaN gives 0, values beyond the
// target's range give its end, and the targets narrower than int32 saturate to int32 first, then truncate. Checked
// conversions keep throwing OverflowException. Runs in Main, so it covers the old interpreter as well as IronIR. Native
// int targets are left out: they saturate to the pointer width, so their results differ between 32- and 64-bit hosts.
class ConversionSaturationTest
{
    static void Main()
    {
        double[] values = { double.NaN, double.PositiveInfinity, double.NegativeInfinity, 1e30, -1e30, 3.7, -3.7, 4294967296.5, -2147483649.0 };
        for (int index = 0; index < values.Length; index++)
        {
            double d = values[index];
            Console.WriteLine(index + ": " + (long)d + " " + (int)d + " " + (ulong)d + " " + (uint)d + " " + (short)d + " " + (byte)d + " " +
                              (int)(char)d + " " + (sbyte)d + " " + (ushort)d);
            float f = (float)d;
            Console.WriteLine("float " + index + ": " + (long)f + " " + (int)f + " " + (ulong)f + " " + (uint)f + " " + (short)f + " " + (byte)f + " " +
                              (int)(char)f + " " + (sbyte)f + " " + (ushort)f);
            try
            {
                Console.WriteLine("checked " + checked((int)d));
            }
            catch (OverflowException)
            {
                Console.WriteLine("checked overflow");
            }
        }
    }
}
