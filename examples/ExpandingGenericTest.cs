// II.9.2: a generic type whose base or interface names it over a larger argument has no finite set of instantiations;
// .NET refuses to load it with TypeLoadException instead of expanding without end.
using System;
using System.Runtime.CompilerServices;

class GB<T>
{
    public virtual string M(string x) { return "GB"; }
}

class Expand<T> : GB<Expand<Expand<T>>>
{
}

interface IGrow<T>
{
}

class GrowInterface<T> : IGrow<GrowInterface<GrowInterface<T>>>
{
}

class Finite<T> : GB<Finite<T>>
{
}

static class Program
{
    [MethodImpl(MethodImplOptions.NoInlining)]
    static string UseExpand() { return new Expand<int>().M("x"); }

    [MethodImpl(MethodImplOptions.NoInlining)]
    static string UseGrow() { return new GrowInterface<int>().ToString(); }

    static void Try(string label, Func<string> action)
    {
        try
        {
            Console.WriteLine(label + ": " + action());
        }
        catch (TypeLoadException exception)
        {
            Console.WriteLine(label + ": " + exception.GetType().Name);
        }
    }

    static void Main()
    {
        Try("expanding base", UseExpand);
        Try("expanding interface", UseGrow);
        Try("finite", () => new Finite<int>().M("y"));
    }
}
