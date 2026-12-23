using System;
using System.Collections.Generic;
using System.Reflection;

// Constructing types through reflection against .NET: MakeArrayType() is the vector and MakeArrayType(1) the
// multi-dimensional array of rank 1, a rank below 1 is rejected, and MakeGenericType and MakeGenericMethod take their
// arguments as params arrays.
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

        Console.WriteLine(typeof(Dictionary<,>).MakeGenericType(typeof(string), typeof(int)));
        Console.WriteLine(typeof(List<>).MakeGenericType(typeof(int[])) == typeof(List<int[]>));
        MethodInfo pair = typeof(TypeConstructionTest).GetMethod("Pair").MakeGenericMethod(typeof(int), typeof(string));
        Console.WriteLine(pair.Invoke(null, new object[] { 4, "x" }));
    }
}
