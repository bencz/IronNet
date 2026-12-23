// Static data stored in the image (FieldRVA, II.16.3.2) is read through its address: stackalloc initializers copy it
// with cpblk from the field's address, which must hold the image bytes rather than zeroed storage.
using System;

static class Program
{
    static unsafe int SumBytes()
    {
        byte* bytes = stackalloc byte[16] { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16 };
        int sum = 0;
        for (int index = 0; index < 16; index++)
        {
            sum += bytes[index];
        }
        Console.WriteLine(bytes[3] + " " + bytes[15]);
        return sum;
    }

    static unsafe void Ints()
    {
        int* values = stackalloc int[6] { 100, -2, 300000, 4, 5, 6 };
        Console.WriteLine(values[0] + " " + values[1] + " " + values[2] + " " + values[5]);
    }

    static void Main()
    {
        Console.WriteLine(SumBytes());
        Ints();
        byte[] array = { 9, 8, 7, 6, 5, 4, 3, 2, 1, 0 };
        Console.WriteLine(array[0] + " " + array[9] + " " + array.Length);
    }
}
