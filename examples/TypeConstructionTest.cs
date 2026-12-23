using System;
using System.Collections.Generic;
using System.Reflection;

// Constructing types through reflection against .NET: MakeArrayType() is the vector and MakeArrayType(1) the
// multi-dimensional array of rank 1, a rank below 1 or above 32 is rejected, byrefs and System.Void are refused where
// the type loader refuses them (the messages name the corlib, which the program replaces), Array.CreateInstance refuses
// void, byref and open element types, the names of types built over a generic type definition, and MakeGenericType and
// MakeGenericMethod take their arguments as params arrays.
class TypeConstructionTest
{
    public static string Pair<A, B>(A a, B b) => typeof(A).Name + "," + typeof(B).Name + ":" + a + "," + b;

    static void Main()
    {
        Type vector = typeof(int).MakeArrayType();
        Type rankOne = typeof(int).MakeArrayType(1);
        Type rankTwo = typeof(string).MakeArrayType(2);
        Console.WriteLine(vector + " " + rankOne + " " + rankTwo + " " + typeof(int[,,]).GetElementType().MakeArrayType(3));
        Console.WriteLine((vector == typeof(int[])) + " " + (rankOne == typeof(int[])) + " " + (rankTwo == typeof(string[,])) + " " + (rankOne == typeof(int).MakeArrayType(1)));
        Console.WriteLine(vector.GetArrayRank() + " " + rankOne.GetArrayRank() + " " + rankTwo.GetArrayRank() + " " + rankOne.IsArray + " " + rankOne.GetElementType());
        Console.WriteLine(rankOne.Name + " " + rankOne.FullName + " " + typeof(int[]).MakeArrayType(1).Name);
        foreach (int rank in new[] { 0, -1 })
        {
            try
            {
                Console.WriteLine(typeof(int).MakeArrayType(rank));
            }
            catch (IndexOutOfRangeException e)
            {
                Console.WriteLine(e.GetType().Name + ": " + e.Message);
            }
        }

        Type byRef = typeof(int).MakeByRefType();
        Func<object>[] constructions =
        {
            () => byRef.MakeByRefType(),
            () => byRef.MakePointerType(),
            () => byRef.MakeArrayType(),
            () => byRef.MakeArrayType(2),
            () => typeof(void).MakeArrayType(),
            () => typeof(void).MakeArrayType(2),
            () => typeof(void).MakePointerType(),
            () => typeof(void).MakeByRefType(),
            () => typeof(int).MakeArrayType(33),
            () => typeof(int).MakeArrayType(32).Name.Length,
            () => Array.CreateInstance(typeof(void), 4),
            () => Array.CreateInstance(byRef, 4),
            () => Array.CreateInstance(typeof(List<>), 4),
            () => Array.CreateInstance(typeof(void), new[] { 2 }, new[] { 1 }),
            () => Array.CreateInstance(typeof(void), -1),
            () => Array.CreateInstance(typeof(int), 1, -1),
            () => Array.CreateInstance(typeof(void), new[] { 1, -2 }),
            () => Array.CreateInstance(typeof(int), new int[0]),
            () => Array.CreateInstance(typeof(int), new[] { 1 }, new[] { 0, 0 }),
            () => Array.CreateInstance(typeof(int), new long[] { 2, 3 }).Length,
            () => Array.CreateInstance(typeof(int), 2, 3).Rank,
            () => typeof(List<>).MakeArrayType(),
            () => typeof(List<>).MakePointerType(),
            () => typeof(List<>).MakeByRefType(),
            () => typeof(Dictionary<,>).MakeArrayType(2),
            () => typeof(int).MakePointerType().MakePointerType(),
            () => typeof(int).MakePointerType().MakeArrayType(),
            () => typeof(int).MakePointerType().MakeByRefType(),
            () => typeof(List<>).GetGenericArguments()[0].MakeArrayType(),
        };
        string corlib = typeof(int).Assembly.FullName;
        foreach (Func<object> construct in constructions)
        {
            try
            {
                object r = construct();
                Type t = r as Type;
                Console.WriteLine(t != null ? t + " | " + (t.FullName ?? "null") + " | " + t.Name : r);
            }
            catch (Exception e)
            {
                Console.WriteLine(e.GetType().Name + ": " + e.Message.Replace(corlib, "<corlib>"));
            }
        }

        Console.WriteLine(typeof(Dictionary<,>).MakeGenericType(typeof(string), typeof(int)));
        Console.WriteLine(typeof(List<>).MakeGenericType(typeof(int[])) == typeof(List<int[]>));
        MethodInfo pair = typeof(TypeConstructionTest).GetMethod("Pair").MakeGenericMethod(typeof(int), typeof(string));
        Console.WriteLine(pair.Invoke(null, new object[] { 4, "x" }));
    }
}
