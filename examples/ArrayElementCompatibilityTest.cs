// I.8.7.1 array-element compatibility: arrays whose element types have the same reduced type (signed and unsigned
// integers of one size, enums and their underlying type) convert to each other and to IList<T> of the other element.
using System;
using System.Collections.Generic;

enum Color
{
    Red,
    Green
}

enum Small : byte
{
    One = 1
}

static class Program
{
    static void Main()
    {
        object ints = new int[] { -1, 2 };
        object colors = new Color[] { Color.Green };
        object bytes = new byte[] { 200 };
        object longs = new long[1];
        object grid = new int[2, 2];

        Console.WriteLine((ints is uint[]) + " " + (ints is Color[]) + " " + (ints is long[]) + " " + (ints is short[]));
        Console.WriteLine((colors is int[]) + " " + (colors is uint[]) + " " + (bytes is sbyte[]) + " " + (bytes is Small[]));
        Console.WriteLine((ints is IList<uint>) + " " + (ints is IReadOnlyList<Color>) + " " + (ints is IEnumerable<ulong>));
        Console.WriteLine((longs is ulong[]) + " " + (grid is uint[,]) + " " + (grid is uint[]) + " " + (ints is bool[]));
        object chars = new char[1];
        object bools = new bool[1];
        object floats = new float[1];
        Console.WriteLine((chars is ushort[]) + " " + (bools is byte[]) + " " + (floats is int[]));
        uint[] unsigned = (uint[])ints;
        Console.WriteLine(unsigned[0] + " " + unsigned[1]);
        int[] fromColors = (int[])colors;
        Console.WriteLine(fromColors[0]);
        sbyte[] signedBytes = (sbyte[])bytes;
        Console.WriteLine(signedBytes[0]);
    }
}
