using System;

// Instance and static field reads and writes.
class Fields
{
    int a;
    int b;
    long c;
    static int counter;
    static long total;

    void Step(int i)
    {
        a += i;
        b ^= a;
        c += b;
    }

    static void Main(string[] args)
    {
        int scale = args.Length > 0 ? int.Parse(args[0]) : 1;
        int n = 1000000 * scale;
        Fields f = new Fields();
        for (int i = 0; i < n; i++)
        {
            f.a += i;
            f.b ^= f.a;
            f.c += f.b;
        }
        for (int i = 0; i < n; i++)
        {
            f.Step(i);
        }
        for (int i = 0; i < n; i++)
        {
            counter++;
            total += counter;
        }
        Console.WriteLine("instance " + f.a + " " + f.b + " " + f.c);
        Console.WriteLine("static " + counter + " " + total);
    }
}
