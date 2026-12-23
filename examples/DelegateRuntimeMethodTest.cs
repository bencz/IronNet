// The runtime-implemented Invoke of a delegate type reached through reflection, single-cast and multicast, and a
// delegate over an extension method closed over a null first argument.
using System;
using System.Reflection;

static class Extensions
{
    public static string Describe(this string text)
    {
        return text == null ? "null receiver" : "receiver " + text;
    }
}

static class Program
{
    static int calls;

    static void Count(int amount)
    {
        calls += amount;
    }

    static void Main()
    {
        Func<int, int> twice = x => x * 2;
        MethodInfo invoke = twice.GetType().GetMethod("Invoke");
        Console.WriteLine("single-cast through reflection: " + invoke.Invoke(twice, new object[] { 21 }));

        Action<int> both = Count;
        both += Count;
        both.GetType().GetMethod("Invoke").Invoke(both, new object[] { 5 });
        Console.WriteLine("multicast through reflection: " + calls);

        string nothing = null;
        Func<string> closedOverNull = nothing.Describe;
        Func<string> closedOverText = "abc".Describe;
        Console.WriteLine(closedOverNull() + ", " + closedOverText());
    }
}
