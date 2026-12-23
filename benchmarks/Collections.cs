using System;
using System.Collections.Generic;

// List<T> and Dictionary<TKey, TValue> of value types, and foreach over a list.
class Collections
{
    static void Main(string[] args)
    {
        int scale = args.Length > 0 ? int.Parse(args[0]) : 1;
        int n = 100000 * scale;
        List<int> list = new List<int>();
        for (int i = 0; i < n; i++)
        {
            list.Add(i ^ 5);
        }
        long sum = 0;
        for (int i = 0; i < list.Count; i++)
        {
            sum += list[i];
        }
        foreach (int value in list)
        {
            sum -= value >> 1;
        }
        Console.WriteLine("list " + list.Count + " " + sum);

        Dictionary<int, int> map = new Dictionary<int, int>();
        for (int i = 0; i < n; i++)
        {
            map[i % 5000] = i;
        }
        long found = 0;
        for (int i = 0; i < n; i++)
        {
            int value;
            if (map.TryGetValue(i % 7000, out value))
            {
                found += value;
            }
        }
        Console.WriteLine("dictionary " + map.Count + " " + found);
    }
}
