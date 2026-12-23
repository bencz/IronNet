using System;
using System.Reflection;

struct InvokePair
{
    public int A;
    public string B;

    public InvokePair(int a, string b)
    {
        A = a;
        B = b;
    }
}

class InvokeTarget
{
    public string Label;

    public InvokeTarget(string label, InvokePair pair)
    {
        Label = label + pair.B + pair.A;
    }

    public static InvokePair Combine(InvokePair pair, int amount, out string text, ref int counter)
    {
        text = "out" + amount;
        counter = counter * 2;
        return new InvokePair(pair.A + amount, pair.B + "!");
    }

    public string Describe(int number, string text, InvokePair pair)
    {
        return Label + ":" + number + text + pair.B + pair.A;
    }
}

class ReflectionInvokeTest
{
    static int Main()
    {
        MethodInfo combine = typeof(InvokeTarget).GetMethod("Combine");
        object[] arguments = new object[] { new InvokePair(1, "x"), 5, null, 21 };
        InvokePair combined = (InvokePair)combine.Invoke(null, arguments);
        Console.WriteLine(combined.A + "," + combined.B + "," + arguments[2] + "," + arguments[3]);

        ConstructorInfo constructor = typeof(InvokeTarget).GetConstructors()[0];
        object target = constructor.Invoke(new object[] { "made-", new InvokePair(7, "p") });
        Console.WriteLine(((InvokeTarget)target).Label);

        MethodInfo describe = typeof(InvokeTarget).GetMethod("Describe");
        for (int i = 0; i < 20; i++)
        {
            Console.WriteLine(describe.Invoke(target, new object[] { i, "s" + i, new InvokePair(i * 3, "q") }));
        }
        return 0;
    }
}
