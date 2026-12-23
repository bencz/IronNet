using System;
using System.Threading;

struct Pair
{
    public int Number;
    public string Text;
}

class Counter
{
    [ThreadStatic] public static int Value;
    [ThreadStatic] public static string Name;
    [ThreadStatic] public static Pair Pair;
    [ThreadStatic] public static long Wide;
    public static int Shared;
}

class Initialized
{
    // The initializer runs once, on the thread that triggers the type initializer; other threads see the default.
    [ThreadStatic] public static int Seeded = 42;
    public static int CctorRuns;

    static Initialized()
    {
        CctorRuns++;
        Console.WriteLine("Initialized.cctor");
    }
}

class Generic<T>
{
    [ThreadStatic] public static T Item;
}

class Program
{
    static string Describe()
    {
        return Counter.Value + " " + (Counter.Name ?? "null") + " " + Counter.Pair.Number + " " + (Counter.Pair.Text ?? "null") + " " + Counter.Wide;
    }

    static void Fill(string prefix, int seed)
    {
        Counter.Value = seed;
        Counter.Name = prefix + "-name";
        Counter.Pair.Number = seed * 2;
        Counter.Pair.Text = prefix + "-pair";
        Counter.Wide = 0x100000000L * seed;
        Counter.Shared += seed;
        Generic<string>.Item = prefix + "-generic";
        Generic<int>.Item = seed + 1000;
    }

    static void Churn()
    {
        object[] garbage = new object[64];
        for (int i = 0; i < 2000; i++)
        {
            garbage[i % garbage.Length] = new string('x', i % 17) + i;
        }
    }

    static void Worker(object state)
    {
        string prefix = (string)state;
        Console.WriteLine(prefix + " first: " + Describe() + " " + (Generic<string>.Item ?? "null") + " " + Generic<int>.Item);
        Console.WriteLine(prefix + " seeded: " + Initialized.Seeded);
        Fill(prefix, prefix.Length);
        Churn();
        GC.Collect();
        Console.WriteLine(prefix + " after: " + Describe() + " " + Generic<string>.Item + " " + Generic<int>.Item);
    }

    static void Main()
    {
        Console.WriteLine("main first: " + Describe());
        Console.WriteLine("main seeded: " + Initialized.Seeded);
        Fill("main", 7);
        Churn();
        GC.Collect();
        Console.WriteLine("main after: " + Describe() + " " + Generic<string>.Item + " " + Generic<int>.Item);

        Thread first = new Thread(Worker);
        first.Start("worker");
        first.Join();

        Thread second = new Thread(Worker);
        second.Start("another");
        second.Join();

        Console.WriteLine("main again: " + Describe() + " " + Generic<string>.Item + " " + Generic<int>.Item);
        Console.WriteLine("main seeded again: " + Initialized.Seeded);
        Console.WriteLine("shared: " + Counter.Shared);
        Console.WriteLine("cctor runs: " + Initialized.CctorRuns);

        Initialized.Seeded = 5;
        Thread third = new Thread(() => Console.WriteLine("lambda seeded: " + Initialized.Seeded));
        third.Start();
        third.Join();
        Console.WriteLine("main seeded last: " + Initialized.Seeded);
    }
}
