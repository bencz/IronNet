using System;

class MainArgumentsTest
{
    static int Main(string[] args)
    {
        Console.WriteLine("argument count: " + args.Length);
        for (int i = 0; i < args.Length; i++)
        {
            Console.WriteLine(i + ": [" + args[i] + "]");
        }
        return 0;
    }
}
