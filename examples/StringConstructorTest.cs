using System;

// The string constructors against .NET: null sources give an empty string, range errors throw
// ArgumentOutOfRangeException with .NET's messages in .NET's order, `fixed` on a string points at its first char,
// and Concat returns its operand when the other one is empty.
unsafe class StringConstructorTest
{
    static void Main()
    {
        try { Console.WriteLine(new string((char[])null).Length); } catch (Exception e) { Console.WriteLine(e.GetType().Name); }
        try { Console.WriteLine(new string((char*)null).Length); } catch (Exception e) { Console.WriteLine(e.GetType().Name); }
        try { Console.WriteLine(new string('a', -1)); } catch (Exception e) { Console.WriteLine(e.GetType().Name + ": " + e.Message); }
        try { Console.WriteLine(new string(new char[3], 1, 5)); } catch (Exception e) { Console.WriteLine(e.GetType().Name + ": " + e.Message); }
        string s = "ABCDE";
        fixed (char* p = s) { Console.WriteLine((int)p[0] + " " + (int)p[1] + " " + (int)p[4]); }
        char[] buffer = { 'x', 'y', '\0' };
        fixed (char* p = buffer) { Console.WriteLine(new string(p) + " " + new string(p, 1, 1) + " " + new string(p, 0, 0).Length); }
        Console.WriteLine(new string((char*)null, 0, 0).Length + " " + new string('q', 0).Length + " " + new string(new char[0]).Length);
        try { new string((char*)null, 0, 1); } catch (Exception e) { Console.WriteLine(e.GetType().Name + ": " + e.Message); }
        try { new string(buffer, -1, 1); } catch (Exception e) { Console.WriteLine(e.GetType().Name + ": " + e.Message); }
        try { new string(buffer, 0, -1); } catch (Exception e) { Console.WriteLine(e.GetType().Name + ": " + e.Message); }
        try { new string((char[])null, 0, 0); } catch (Exception e) { Console.WriteLine(e.GetType().Name + ": " + e.Message); }
        try { fixed (char* p = buffer) { new string(p, -1, 1); } } catch (Exception e) { Console.WriteLine(e.GetType().Name + ": " + e.Message); }
        string a = "abc";
        Console.WriteLine(ReferenceEquals(string.Concat(a, ""), a) + " " + ReferenceEquals(string.Concat("", ""), string.Empty));
    }
}
