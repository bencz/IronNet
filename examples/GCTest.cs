using System;

class GCTest
{
    static void NullArgument(string name, Action action)
    {
        try
        {
            action();
            Console.WriteLine(name + "(null): no exception");
        }
        catch (ArgumentNullException e)
        {
            Console.WriteLine(name + "(null): ArgumentNullException " + e.ParamName);
        }
    }

    static void Main()
    {
        Console.WriteLine("=== GC Test ===");
        
        // Get initial memory
        long initialMem = GC.GetTotalMemory(false);
        Console.WriteLine("Initial memory is non-negative: " + (initialMem >= 0));
        
        // Allocate some objects
        Console.WriteLine("Allocating objects...");
        for (int i = 0; i < 100; i++)
        {
            int[] arr = new int[100];
            arr[0] = i;
        }
        
        long afterAlloc = GC.GetTotalMemory(false);
        Console.WriteLine("Memory after allocation is non-negative: " + (afterAlloc >= 0));
        
        // Force GC
        Console.WriteLine("Forcing GC collection...");
        GC.Collect();
        
        long afterGC = GC.GetTotalMemory(false);
        Console.WriteLine("Memory after GC is non-negative: " + (afterGC >= 0));
        
        NullArgument("SuppressFinalize", () => GC.SuppressFinalize(null));
        NullArgument("ReRegisterForFinalize", () => GC.ReRegisterForFinalize(null));
        NullArgument("GetGeneration(object)", () => GC.GetGeneration((object)null));
        NullArgument("KeepAlive", () => GC.KeepAlive(null));

        Console.WriteLine("=== GC Test Complete ===");
    }
}
