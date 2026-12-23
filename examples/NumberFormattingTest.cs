using System;
using System.Globalization;

// Numeric formatting against .NET: standard and custom format strings for integers, Double and Single, in the
// invariant culture (shortest round-trip digits, ties to even, custom-format rounding, group separators).
class NumberFormattingTest
{
    static void Main()
    {
        CultureInfo ci = CultureInfo.InvariantCulture;
        double[] doubles = { 0.125, 2.5, 0.5, 1.5, 0.375, 1e23, 0.1, 0.005, 0.006, 1234.5678, -0.0, 1.0 / 3, 123456789012345678.0, 1e-7, 5e-324, double.MaxValue, 0.0045, 2.675 };
        string[] formats = { "F2", "F0", "E3", "G17", "G", "R", "N2", "P1", "0.00", "#,##0.0#", "0.###E+0", "F20", "E", "G3", "C" };
        foreach (double value in doubles)
        {
            string line = value.ToString(ci) + ":";
            foreach (string format in formats)
            {
                line += " " + format + "=" + value.ToString(format, ci);
            }
            Console.WriteLine(line);
        }

        float[] singles = { 0.1f, 1.1f, 3.4e38f, 1e-45f, 16777217f, 0.3f };
        foreach (float value in singles)
        {
            Console.WriteLine(value.ToString(ci) + " " + value.ToString("R", ci) + " " + value.ToString("G9", ci) + " " + value.ToString("F3", ci) + " " + value.ToString("E", ci));
        }

        int[] integers = { 0, 7, -7, 255, int.MinValue, int.MaxValue, 1234567 };
        foreach (int value in integers)
        {
            Console.WriteLine(value.ToString(ci) + " " + value.ToString("X", ci) + " " + value.ToString("x8", ci) + " " + value.ToString("D5", ci) + " " +
                              value.ToString("N0", ci) + " " + value.ToString("N", ci) + " " + value.ToString("E2", ci) + " " + value.ToString("F1", ci) + " " +
                              value.ToString("P0", ci) + " " + value.ToString("C", ci) + " " + value.ToString("0000", ci) + " " + value.ToString("#,#", ci) + " " +
                              value.ToString("G2", ci) + " " + value.ToString("B", ci) + " " + value.ToString("pos;neg;zero", ci));
        }

        Console.WriteLine(long.MinValue.ToString("X", ci) + " " + ulong.MaxValue.ToString("N0", ci) + " " + ((byte)200).ToString("X", ci) + " " +
                          ((sbyte)-1).ToString("X", ci) + " " + ((short)-1).ToString("x", ci));
        Console.WriteLine(1e15.ToString(ci) + " " + 1e16.ToString(ci) + " " + 123456789012345.0.ToString(ci) + " " + (-60.0).ToString(ci) + " " + 1e-5.ToString(ci) + " " + 0.0001.ToString(ci));
    }
}
