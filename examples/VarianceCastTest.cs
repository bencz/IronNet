using System;
using System.Collections;
using System.Collections.Generic;
using System.Linq;

class VarianceCastTest
{
    static int Main()
    {
        object range = Enumerable.Range(1, 2);
        object ints = new List<int>();
        object strings = new List<string>();
        object comparer = Comparer<object>.Default;

        Console.WriteLine("range is IEnumerable<object>: " + (range is IEnumerable<object>));
        Console.WriteLine("List<int> is IEnumerable<object>: " + (ints is IEnumerable<object>));
        Console.WriteLine("List<int> is IEnumerable<int?>: " + (ints is IEnumerable<int?>));
        Console.WriteLine("List<int> is IEnumerable<int>: " + (ints is IEnumerable<int>));
        Console.WriteLine("List<string> is IEnumerable<object>: " + (strings is IEnumerable<object>));
        Console.WriteLine("List<string> is IEnumerable<IComparable>: " + (strings is IEnumerable<IComparable>));
        Console.WriteLine("List<string> is IList<object>: " + (strings is IList<object>));
        Console.WriteLine("Comparer<object> is IComparer<string>: " + (comparer is IComparer<string>));
        Console.WriteLine("Comparer<object> is IComparer<int>: " + (comparer is IComparer<int>));
        Console.WriteLine("int[] is IEnumerable<object>: " + ((object)new int[1] is IEnumerable<object>));

        int total = 0;
        foreach (object item in ((IEnumerable)Enumerable.Range(3, 2)).Cast<object>())
        {
            total += (int)item;
        }
        Console.WriteLine("cast range total: " + total);

        try
        {
            IEnumerable<object> wrong = (IEnumerable<object>)range;
            Console.WriteLine("cast succeeded: " + (wrong != null));
        }
        catch (InvalidCastException)
        {
            Console.WriteLine("cast to IEnumerable<object> throws InvalidCastException");
        }
        return 0;
    }
}
