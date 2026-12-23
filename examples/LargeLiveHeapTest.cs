using System;
using System.Collections.Generic;

class LargeLiveHeapTest
{
    // A large live array keeps the heap above the first collection threshold while the loop allocates: collections must
    // become rarer as the live heap grows, and data-only objects must not be scanned element by element.
    static int Main()
    {
        int[] large = new int[262144];
        for (int i = 0; i < large.Length; i++)
        {
            large[i] = i;
        }

        List<object> kept = new List<object>();
        long sum = 0;
        for (int i = 0; i < 30000; i++)
        {
            object boxed = i;
            if ((i & 255) == 0)
            {
                kept.Add(boxed);
            }
            sum += (int)boxed;
        }

        Console.WriteLine("sum: " + sum);
        Console.WriteLine("kept: " + kept.Count);
        Console.WriteLine("large array intact: " + (large[262143] == 262143));
        return 0;
    }
}
