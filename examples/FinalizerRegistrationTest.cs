using System;
using System.Collections.Generic;
using System.Runtime.CompilerServices;

// GC.SuppressFinalize and GC.ReRegisterForFinalize as .NET counts them: a registration per allocation and per
// re-registration of an object that is not suppressed, so a live object re-registered twice is finalized three times;
// re-registration after suppression only lifts it. A finalizer that resurrects its object and allocates, and an object
// re-registered after its finalizer ran.
sealed class Counted
{
    public static int Runs;

    ~Counted()
    {
        Runs++;
    }
}

sealed class Resurrecting
{
    public static Resurrecting Saved;
    public static int Runs;
    public List<string> Notes;

    ~Resurrecting()
    {
        Runs++;
        Notes = new List<string>();
        Notes.Add("finalized " + Runs);
        Saved = this;
    }
}

static class FinalizerRegistrationTest
{
    [MethodImpl(MethodImplOptions.NoInlining)]
    static void RegisterTwiceMore()
    {
        Counted counted = new Counted();
        GC.ReRegisterForFinalize(counted);
        GC.ReRegisterForFinalize(counted);
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    static void SuppressTwiceThenRegister()
    {
        Counted counted = new Counted();
        GC.SuppressFinalize(counted);
        GC.SuppressFinalize(counted);
        GC.ReRegisterForFinalize(counted);
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    static void SuppressAfterRegister()
    {
        Counted counted = new Counted();
        GC.ReRegisterForFinalize(counted);
        GC.SuppressFinalize(counted);
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    static void MakeResurrecting()
    {
        new Resurrecting();
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    static void DropSaved(bool reRegister)
    {
        Resurrecting saved = Resurrecting.Saved;
        Resurrecting.Saved = null;
        if (reRegister)
        {
            GC.ReRegisterForFinalize(saved);
        }
    }

    static void Collect()
    {
        GC.Collect();
        GC.WaitForPendingFinalizers();
    }

    static void Main()
    {
        RegisterTwiceMore();
        Collect();
        Console.WriteLine("Live object re-registered twice: " + Counted.Runs);

        Counted.Runs = 0;
        SuppressTwiceThenRegister();
        Collect();
        Console.WriteLine("Suppressed twice, re-registered once: " + Counted.Runs);

        Counted.Runs = 0;
        SuppressAfterRegister();
        Collect();
        Console.WriteLine("Re-registered once, then suppressed: " + Counted.Runs);

        MakeResurrecting();
        Collect();
        Console.WriteLine("Resurrected: " + Resurrecting.Runs + ", " + (Resurrecting.Saved != null) + ", " + Resurrecting.Saved.Notes[0]);
        DropSaved(false);
        Collect();
        Console.WriteLine("Dropped without re-registration: " + Resurrecting.Runs);

        MakeResurrecting();
        Collect();
        DropSaved(true);
        Collect();
        Console.WriteLine("Re-registered after its finalizer ran: " + Resurrecting.Runs + ", " + Resurrecting.Saved.Notes[0]);
        DropSaved(false);
    }
}
