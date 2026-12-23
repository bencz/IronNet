using System;
using System.Collections.Generic;
using System.Threading;

// Members whose shape decides whether code compiled against the reference assemblies binds: the string indexer
// (get_Chars), Dictionary's enumerator structs, field-like events (Interlocked.CompareExchange<T>), the argument
// exception constructors, the Interlocked overloads, delegates of up to 16 parameters and Type.IsSubclassOf.
class BindingShapeTest
{
    class A { }
    class B : A { }
    class C : B { }
    interface I { }

    static event Action Changed;

    static void Main()
    {
        string s = "hello";
        Console.WriteLine(s[1]);
        foreach (char c in s)
        {
            Console.Write(c);
        }
        Console.WriteLine();

        Dictionary<string, int> d = new Dictionary<string, int>();
        d["a"] = 1;
        d["b"] = 2;
        foreach (KeyValuePair<string, int> kv in d)
        {
            Console.WriteLine(kv.Key + "=" + kv.Value);
        }
        foreach (string k in d.Keys)
        {
            Console.Write(k);
        }
        foreach (int v in d.Values)
        {
            Console.Write(v);
        }
        Console.WriteLine();

        Changed += () => Console.WriteLine("event raised");
        Changed();

        try
        {
            throw new ArgumentException("message", "param");
        }
        catch (ArgumentException e)
        {
            Console.WriteLine(e.Message + " / " + e.ParamName);
        }

        string text = "a";
        Console.WriteLine(Interlocked.Exchange(ref text, "b") + text);
        object box = text;
        Console.WriteLine(Interlocked.CompareExchange(ref box, "c", text) + " " + box);
        double dd = 1.5;
        Console.WriteLine(Interlocked.CompareExchange(ref dd, 2.5, 1.5) + " " + dd);
        float ff = 1.5f;
        Console.WriteLine(Interlocked.Exchange(ref ff, 3.5f) + " " + ff);
        IntPtr ip = new IntPtr(5);
        Console.WriteLine(Interlocked.Exchange(ref ip, new IntPtr(9)) + " " + ip + " " + Interlocked.CompareExchange(ref ip, IntPtr.Zero, new IntPtr(9)) + " " + ip);
        long big = 5;
        Console.WriteLine(Interlocked.Read(ref big));

        Func<int, int, int, int, int, int, int, int, int, int, int, int, int, int, int, int, int> f16 =
            (a, b, c, e, f, g, h, i, j, k, l, m, n, o, p, q) => a + b + c + e + f + g + h + i + j + k + l + m + n + o + p + q;
        Console.WriteLine(f16(1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16));
        Action<int, int, int, int, int> a5 = (a, b, c, e, f) => Console.WriteLine(a * b * c * e * f);
        a5(1, 2, 3, 4, 5);
        Console.WriteLine(typeof(C).IsSubclassOf(typeof(A)) + " " + typeof(A).IsSubclassOf(typeof(A)) + " " + typeof(A).IsSubclassOf(typeof(C)) + " " +
                          typeof(C).IsSubclassOf(typeof(object)) + " " + typeof(int).IsSubclassOf(typeof(ValueType)) + " " + typeof(C).IsSubclassOf(typeof(I)));
    }
}
