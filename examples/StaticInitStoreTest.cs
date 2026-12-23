using System;

class Holder
{
    public static object Value;
    public static string Log;

    // The first access to Holder is the store below, so this initializer runs while the stored value is in flight.
    static Holder()
    {
        string text = "";
        for (int i = 0; i < 200; i++)
        {
            text += i.ToString();
        }
        Log = text.Length.ToString();
    }
}

class StaticInitStoreTest
{
    static int Main()
    {
        Holder.Value = new int[] { 1, 2, 3, 4, 5, 6, 7, 8 };
        int[] stored = (int[])Holder.Value;
        int sum = 0;
        foreach (int item in stored)
        {
            sum += item;
        }
        Console.WriteLine("sum of the stored array: " + sum);
        Console.WriteLine("initializer ran: " + Holder.Log);
        return 0;
    }
}
