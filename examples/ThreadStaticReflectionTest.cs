using System;
using System.Reflection;
using System.Threading;

// FieldInfo.GetValue and SetValue on [ThreadStatic] fields against .NET: each thread sees its own copy, which starts
// at the default value, and the attribute has .NET's shape.
class ThreadStaticReflectionTest
{
    class C
    {
        [ThreadStatic] public static int T;
        [ThreadStatic] public static string S;

        // Never called: it only tells the compiler that the fields are written.
        internal static void Reset()
        {
            T = 0;
            S = null;
        }
    }

    static void Main()
    {
        FieldInfo number = typeof(C).GetField("T");
        FieldInfo text = typeof(C).GetField("S");
        number.SetValue(null, 7);
        text.SetValue(null, "main");
        Console.WriteLine(number.GetValue(null) + " " + text.GetValue(null));
        Thread worker = new Thread(() =>
        {
            Console.WriteLine("worker " + number.GetValue(null) + " " + (text.GetValue(null) ?? "null"));
            number.SetValue(null, 11);
            text.SetValue(null, "worker");
            Console.WriteLine("worker " + number.GetValue(null) + " " + text.GetValue(null));
        });
        worker.Start();
        worker.Join();
        Console.WriteLine(number.GetValue(null) + " " + text.GetValue(null) + " " + number.IsStatic + " " + number.Attributes);
        Type attribute = typeof(ThreadStaticAttribute);
        Console.WriteLine(attribute.IsSealed + " " + attribute.BaseType.Name + " " + new ThreadStaticAttribute().GetType().Name);
    }
}
