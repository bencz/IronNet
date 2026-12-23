using System;
using System.Collections.Generic;

class ArrayCovarianceTest
{
    static int Main()
    {
        object strings = new string[] { "a", "b" };
        object ints = new int[] { 1 };

        Console.WriteLine("string[] is IList<object>: " + (strings is IList<object>));
        Console.WriteLine("string[] is ICollection<IComparable>: " + (strings is ICollection<IComparable>));
        Console.WriteLine("int[] is IList<object>: " + (ints is IList<object>));
        Console.WriteLine("int[] is IList<int>: " + (ints is IList<int>));

        IList<object> list = (IList<object>)strings;
        Console.WriteLine("count: " + list.Count + ", first: " + list[0] + ", index of b: " + list.IndexOf("b"));
        list[1] = "c";
        Console.WriteLine("after store: " + ((string[])strings)[1]);

        try
        {
            list[0] = 42;
            Console.WriteLine("stored an int into a string[]");
        }
        catch (ArrayTypeMismatchException exception)
        {
            Console.WriteLine("wrong element type: " + exception.GetType().Name);
        }

        object[] covariant = new string[] { "x" };
        try
        {
            ref object slot = ref covariant[0];
            Console.WriteLine("reference to a covariant element: " + slot);
        }
        catch (ArrayTypeMismatchException exception)
        {
            Console.WriteLine("reference to a covariant element: " + exception.GetType().Name);
        }
        object[] exact = new object[] { "y" };
        ref object exactSlot = ref exact[0];
        exactSlot = 7;
        Console.WriteLine("reference to an exact element: " + exact[0]);

        try
        {
            list.Add("d");
        }
        catch (NotSupportedException exception)
        {
            Console.WriteLine("add: " + exception.Message);
        }
        return 0;
    }
}
