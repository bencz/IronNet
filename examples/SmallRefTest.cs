using System;
using System.Collections.Generic;

// Managed pointers to locals and arguments narrower than int32. A wrong byte offset inside the storage of such a value
// shows on big-endian hosts as zero or as the value shifted by a multiple of eight bits.
enum Small : byte { Zero, One, Big = 200 }

enum Signed : short { Low = -300, High = 300 }

static class SmallRefTest
{
    static byte ReadByte(ref byte value) { return value; }
    static sbyte ReadSByte(ref sbyte value) { return value; }
    static short ReadShort(ref short value) { return value; }
    static ushort ReadUShort(ref ushort value) { return value; }
    static char ReadChar(ref char value) { return value; }
    static bool ReadBool(ref bool value) { return value; }

    static void WriteByte(ref byte value, byte next) { value = next; }
    static void WriteSByte(ref sbyte value, sbyte next) { value = next; }
    static void WriteShort(ref short value, short next) { value = next; }
    static void WriteUShort(ref ushort value, ushort next) { value = next; }
    static void WriteChar(ref char value, char next) { value = next; }
    static void WriteBool(ref bool value, bool next) { value = next; }

    static void Increment(ref sbyte value) { value++; }
    static void Increment(ref short value) { value++; }

    static T Echo<T>(ref T value) { return value; }

    static int Compare<T>(T left, T right) { return Comparer<T>.Default.Compare(left, right); }

    // The callee takes the address of its own argument.
    static string OwnArguments(byte b, sbyte s, short h, ushort u, char c, bool f)
    {
        WriteByte(ref b, (byte)(b + 1));
        WriteSByte(ref s, (sbyte)(s - 1));
        WriteShort(ref h, (short)(h * 2));
        WriteUShort(ref u, (ushort)(u + 2));
        WriteChar(ref c, (char)(c + 1));
        WriteBool(ref f, !f);
        return ReadByte(ref b) + " " + ReadSByte(ref s) + " " + ReadShort(ref h) + " " + ReadUShort(ref u) + " " +
               ReadChar(ref c) + " " + ReadBool(ref f) + " | " + b + " " + s + " " + h + " " + u + " " + c + " " + f;
    }

    static void Main()
    {
        byte b = 200;
        sbyte s = -100;
        short h = -30000;
        ushort u = 60000;
        char c = 'Z';
        bool f = true;

        Console.WriteLine("read: " + ReadByte(ref b) + " " + ReadSByte(ref s) + " " + ReadShort(ref h) + " " + ReadUShort(ref u) + " " +
                          ReadChar(ref c) + " " + ReadBool(ref f));

        WriteByte(ref b, 7);
        WriteSByte(ref s, 5);
        WriteShort(ref h, 1234);
        WriteUShort(ref u, 65535);
        WriteChar(ref c, 'a');
        WriteBool(ref f, false);
        Console.WriteLine("written: " + b + " " + s + " " + h + " " + u + " " + c + " " + f);
        Console.WriteLine("compare: " + (s == 5) + " " + (s > 0) + " " + (h == 1234) + " " + (u == 65535) + " " + (b < 8));

        sbyte minus = -1;
        Increment(ref minus);
        short minusShort = -1;
        Increment(ref minusShort);
        Console.WriteLine("increment from -1: " + minus + " " + minusShort + " " + (minus == 0) + " " + (minusShort == 0));

        sbyte flip = -128;
        WriteSByte(ref flip, 127);
        Console.WriteLine("sign flip: " + flip + " " + (flip > 0) + " " + (int)flip);

        Console.WriteLine("ToString: " + b.ToString() + " " + s.ToString() + " " + h.ToString() + " " + u.ToString() + " " +
                          c.ToString() + " " + f.ToString());
        Console.WriteLine("generic: " + Echo(ref b) + " " + Echo(ref s) + " " + Echo(ref h) + " " + Echo(ref u) + " " +
                          Echo(ref c) + " " + Echo(ref f));

        Small small = Small.Big;
        Signed signed = Signed.Low;
        Console.WriteLine("enum: " + small + " " + small.ToString() + " " + signed + " " + Echo(ref small) + " " + Echo(ref signed) + " " +
                          small.CompareTo(Small.One) + " " + Compare(Small.Big, Small.One) + " " + Compare(Signed.Low, Signed.High) + " " +
                          small.GetHashCode() + " " + small.Equals(Small.Big) + " " + ((byte)small));

        Console.WriteLine("arguments: " + OwnArguments(250, -128, -16384, 1, 'y', false));

        byte[] bytes = { 1, 2, 3 };
        WriteByte(ref bytes[1], 99);
        short[] shorts = { -1, -2 };
        WriteShort(ref shorts[0], 300);
        Console.WriteLine("elements: " + bytes[0] + " " + bytes[1] + " " + bytes[2] + " " + shorts[0] + " " + shorts[1]);
    }
}
