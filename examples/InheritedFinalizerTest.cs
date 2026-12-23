// Finalizers are inherited (II.10.3: a class without its own Finalize uses the override in its base class's slot), a
// derived override replaces the base one, and a class whose chain overrides nothing has no finalizer.
using System;
using System.Runtime.CompilerServices;

class Base
{
    public static int BaseRuns;
    public static int BaseRunsOnDerived;

    ~Base()
    {
        if (GetType() == typeof(Base))
        {
            BaseRuns++;
        }
        else
        {
            BaseRunsOnDerived++;
        }
    }
}

class Inheriting : Base
{
}

class InheritingDeeper : Inheriting
{
}

class Overriding : Base
{
    public static int OverrideRuns;

    ~Overriding()
    {
        OverrideRuns++;
    }
}

class Plain
{
    public static int Constructed;

    public Plain()
    {
        Constructed++;
    }
}

static class Program
{
    [MethodImpl(MethodImplOptions.NoInlining)]
    static void Allocate()
    {
        new Base();
        new Inheriting();
        new InheritingDeeper();
        new Overriding();
        new Plain();
    }

    static void Main()
    {
        Allocate();
        GC.Collect();
        GC.WaitForPendingFinalizers();
        Console.WriteLine("Base on Base: " + Base.BaseRuns);
        Console.WriteLine("Base on derived classes: " + Base.BaseRunsOnDerived);
        Console.WriteLine("Overriding: " + Overriding.OverrideRuns);
        Console.WriteLine("Plain constructed: " + Plain.Constructed);
    }
}
