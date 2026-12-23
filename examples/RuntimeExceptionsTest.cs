using System;
using System.Threading;

class RuntimeExceptionsTest
{
    static void Report(string label, Action action)
    {
        try
        {
            action();
            Console.WriteLine(label + ": no exception");
        }
        catch (Exception exception)
        {
            Console.WriteLine(label + ": " + exception.GetType().FullName + ": " + exception.Message);
        }
    }

    static int Main()
    {
        Report("Monitor.Exit without Enter", () => Monitor.Exit(new object()));
        Report("Storing an int into a string[] seen as object[]", () =>
        {
            object[] items = new string[1];
            items[0] = 1;
        });
        Report("Reading past the end of an array", () =>
        {
            int[] numbers = new int[2];
            Console.WriteLine(numbers[2]);
        });
        Report("Dividing by zero", () =>
        {
            int zero = 0;
            Console.WriteLine(1 / zero);
        });
        Report("Calling through a null reference", () =>
        {
            string text = null;
            Console.WriteLine(text.Length);
        });
        Report("Current directory is available", () => Console.WriteLine(Environment.CurrentDirectory.Length > 0));
        Report("Allocating an array longer than Array.MaxLength", () =>
        {
            long[] huge = new long[int.MaxValue];
            Console.WriteLine(huge.Length);
        });
        Report("Storing a string into a string[] seen as object[]", () =>
        {
            object[] items = new string[1];
            items[0] = "fits";
        });
        return 0;
    }
}
