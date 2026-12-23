using System;

// Loads and stores on int, object and struct arrays.
struct Pair
{
    public int X;
    public int Y;
}

class Arrays
{
    static void Main(string[] args)
    {
        int scale = args.Length > 0 ? int.Parse(args[0]) : 1;
        int[] ints = new int[1024];
        object[] objects = new object[256];
        Pair[] pairs = new Pair[256];
        string text = "x";
        long sum = 0;
        for (int round = 0; round < 2000 * scale; round++)
        {
            for (int i = 0; i < ints.Length; i++)
            {
                ints[i] = ints[i] + i + round;
            }
            for (int i = 0; i < pairs.Length; i++)
            {
                pairs[i].X += i;
                pairs[i].Y = pairs[i].X ^ round;
            }
            for (int i = 0; i < objects.Length; i++)
            {
                objects[i] = text;
                if (objects[i] != null)
                {
                    sum++;
                }
            }
        }
        for (int i = 0; i < ints.Length; i++)
        {
            sum += ints[i];
        }
        for (int i = 0; i < pairs.Length; i++)
        {
            sum += pairs[i].X + pairs[i].Y;
        }
        Console.WriteLine("arrays " + sum);
    }
}
