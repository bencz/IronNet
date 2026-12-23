using System;
using System.Collections.Generic;

// Type.ToString, Name, FullName and Namespace as .NET writes them: generic instances and definitions, nested types of
// generic types, arrays of every rank, pointers, byrefs and generic parameters. FullName of a constructed generic type
// holds assembly-qualified arguments, whose assembly identity differs from .NET's System.Private.CoreLib, so only its
// shape is printed for those.
class Outer<T>
{
    public class Inner
    {
    }

    public class InnerG<U>
    {
    }
}

class TypeNameTest
{
    static void P(Type t)
    {
        string fullName = t.FullName;
        if (fullName != null && t.IsGenericType && !t.IsGenericTypeDefinition)
        {
            fullName = fullName.Substring(0, fullName.IndexOf('[')) + "[[...]]";
        }
        else if (fullName != null && fullName.Contains("[["))
        {
            fullName = fullName.Substring(0, fullName.IndexOf("[[")) + "[[...]]...";
        }
        Console.WriteLine(t + " | " + t.Name + " | " + (fullName ?? "null") + " | " + (t.Namespace ?? "null"));
    }

    static unsafe void Main()
    {
        P(typeof(int));
        P(typeof(List<int>));
        P(typeof(List<>));
        P(typeof(List<int>.Enumerator));
        P(typeof(Dictionary<int, string>.KeyCollection));
        P(typeof(int[]));
        P(typeof(int[,]));
        P(typeof(string[][]));
        P(typeof(int*));
        P(typeof(int).MakeByRefType());
        P(typeof(List<int>[]));
        P(typeof(Outer<int>.Inner));
        P(typeof(Outer<>.Inner));
        P(typeof(Outer<string>.InnerG<int>));
        P(typeof(TypeNameTest));
        P(typeof(List<>).GetGenericArguments()[0]);
        P(typeof(KeyValuePair<string, List<int>>));
        P(typeof(int?));
        P(typeof(Action<int[]>));
        Console.WriteLine(typeof(int[]).Assembly == typeof(int).Assembly);
        Console.WriteLine(typeof(List<string>).Assembly == typeof(List<>).Assembly);
        Console.WriteLine(typeof(int).AssemblyQualifiedName.StartsWith("System.Int32, "));
        Console.WriteLine(typeof(List<>).GetGenericArguments()[0].AssemblyQualifiedName == null);
        try
        {
            System.Reflection.Assembly.GetAssembly(null);
        }
        catch (ArgumentNullException e)
        {
            Console.WriteLine(e.Message);
        }
    }
}
