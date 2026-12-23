using System;

struct Quad
{
    public long A;
    public long B;
    public long C;
    public long D;
}

struct Vector3
{
    public double X;
    public double Y;
    public double Z;

    public Vector3(double x, double y, double z)
    {
        X = x;
        Y = y;
        Z = z;
    }
}

class Holder
{
    public Quad Value;
}

class StructCopyLoopTest
{
    static Quad[] s_quads = new Quad[10];

    static Vector3 Add(Vector3 left, Vector3 right)
    {
        return new Vector3(left.X + right.X, left.Y + right.Y, left.Z + right.Z);
    }

    // Loops whose only allocations are value-type copies read from storage the evaluation stack no longer holds; under
    // --gc-stress each copy collects, so a source left without a root shows up as wrong sums.
    static int Main()
    {
        for (int i = 0; i < s_quads.Length; i++)
        {
            s_quads[i].A = i;
            s_quads[i].C = i + 1;
            s_quads[i].D = 2 * i;
        }

        long sum = 0;
        for (int i = 0; i < 200000; i++)
        {
            Quad copy = s_quads[i % 10];
            sum += copy.A + copy.C + copy.D;
        }
        Console.WriteLine("array element copies: " + sum);

        Holder holder = new Holder();
        holder.Value.B = 3;
        long fieldSum = 0;
        for (int i = 0; i < 50000; i++)
        {
            Quad copy = holder.Value;
            fieldSum += copy.B;
        }
        Console.WriteLine("field copies: " + fieldSum);

        Vector3 accumulator = new Vector3(0, 0, 0);
        Vector3 one = new Vector3(1, 2, 3);
        for (int i = 0; i < 50000; i++)
        {
            accumulator = Add(accumulator, one);
        }
        Console.WriteLine("by-value arguments: " + accumulator.X + " " + accumulator.Y + " " + accumulator.Z);
        return 0;
    }
}
