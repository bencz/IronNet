using System;
using System.Collections;
using System.Collections.Generic;
using System.Linq;

// Members the corlib offers beyond .NET Standard 2.0, against .NET: BitArray.LeftShift and RightShift over lengths and
// shift counts around the 32-bit word boundaries (and past the length), their argument check and the bits a shift
// leaves when the array grows; SortedSet.TryGetValue on a set with a comparer and on a view.
class BitArrayShiftTest
{
    static string Bits(BitArray bits)
    {
        char[] chars = new char[bits.Length];
        for (int i = 0; i < bits.Length; i++)
        {
            chars[i] = bits[i] ? '1' : '0';
        }
        return new string(chars);
    }

    static void Main()
    {
        foreach (int length in new[] { 0, 1, 7, 31, 32, 33, 64, 65, 100 })
        {
            foreach (int shift in new[] { 0, 1, 5, 31, 32, 33, 64, 99, 100, 101, 1000 })
            {
                Random random = new Random(length * 1000 + shift);
                bool[] values = new bool[length];
                for (int i = 0; i < length; i++)
                {
                    values[i] = random.Next(2) == 1;
                }
                BitArray left = new BitArray(values);
                BitArray right = new BitArray(values);
                Console.WriteLine(length + "," + shift + ":" + Bits(left.LeftShift(shift)) + " " + Bits(right.RightShift(shift)) + " " + ReferenceEquals(left, left.LeftShift(0)));
            }
        }
        foreach (bool leftShift in new[] { true, false })
        {
            try
            {
                if (leftShift)
                {
                    new BitArray(4).LeftShift(-1);
                }
                else
                {
                    new BitArray(4).RightShift(-1);
                }
            }
            catch (ArgumentOutOfRangeException e)
            {
                Console.WriteLine(e.GetType().Name + ": " + e.Message);
            }
        }
        BitArray grown = new BitArray(40, true);
        grown.LeftShift(3);
        grown.Length = 45;
        Console.WriteLine(Bits(grown));

        SortedSet<string> set = new SortedSet<string>(StringComparer.OrdinalIgnoreCase) { "Apple", "banana" };
        Console.WriteLine(set.TryGetValue("APPLE", out string found) + " " + found + " " + set.TryGetValue("cherry", out string missing) + " " + (missing == null));
        SortedSet<int> view = new SortedSet<int>(Enumerable.Range(0, 20)).GetViewBetween(5, 10);
        Console.WriteLine(view.TryGetValue(7, out int inside) + " " + inside + " " + view.TryGetValue(12, out int outside) + " " + outside);
    }
}
