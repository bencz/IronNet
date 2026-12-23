using System;

sealed class FinalizedResource
{
    public static int FinalizedCount;

    ~FinalizedResource()
    {
        FinalizedCount++;
    }
}

class FinalizerTest
{
    static void AllocateFinalizable()
    {
        new FinalizedResource();
    }

    static void AllocateSuppressed()
    {
        FinalizedResource resource = new FinalizedResource();
        GC.SuppressFinalize(resource);
    }

    static void AllocateReregistered()
    {
        FinalizedResource resource = new FinalizedResource();
        GC.SuppressFinalize(resource);
        GC.ReRegisterForFinalize(resource);
    }

    static void Main()
    {
        AllocateFinalizable();
        GC.Collect();
        GC.WaitForPendingFinalizers();
        Console.WriteLine(FinalizedResource.FinalizedCount);

        AllocateSuppressed();
        GC.Collect();
        GC.WaitForPendingFinalizers();
        Console.WriteLine(FinalizedResource.FinalizedCount);

        AllocateReregistered();
        GC.Collect();
        GC.WaitForPendingFinalizers();
        Console.WriteLine(FinalizedResource.FinalizedCount);
    }
}
