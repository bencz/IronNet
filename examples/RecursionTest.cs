using System;

class RecursionTest
{
    // Eight operands wait on the evaluation stack in every frame while the recursive call runs.
    static int Pending(int depth)
    {
        return depth == 0 ? 0 : 1 + (2 + (3 + (4 + (5 + (6 + (7 + (8 + Pending(depth - 1)))))))) - 35;
    }

    static long Sum(int depth)
    {
        return depth == 0 ? 0 : depth + Sum(depth - 1);
    }

    static int Main()
    {
        Console.WriteLine(Pending(100));
        Console.WriteLine(Sum(200));
        return 0;
    }
}
