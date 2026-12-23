// Interface dispatch follows the interface map of II.12.2: the class that lists the interface maps each of its methods,
// a newslot method of a derived class opens a new slot and does not take the interface's, an override of the mapped
// method's slot does, and an explicit implementation of another interface with the same member name never does.
using System;

namespace InterfaceSlots
{
    interface I
    {
        int M();
    }

    class B : I
    {
        public virtual int M() { return 1; }
    }

    class D : B
    {
        public new virtual int M() { return 2; }
    }

    class E : D
    {
        public override int M() { return 4; }
    }

    class F : B
    {
        public override int M() { return 3; }
    }

    class B2 : I
    {
        public int M() { return 5; }
    }

    class F2 : B2
    {
        public new virtual int M() { return 6; }
    }

    class Again : D, I
    {
    }

    interface IA
    {
        int M();
    }

    interface IB
    {
        int M();
    }

    class C1 : IA, IB
    {
        int IB.M() { return 2; }
        public int M() { return 1; }
    }

    class C2 : IA, IB
    {
        int IB.M() { return 2; }
        public virtual int M() { return 1; }
    }

    abstract class AbstractBase : I
    {
        public abstract int M();
    }

    class Concrete : AbstractBase
    {
        public override int M() { return 7; }
    }

    static class Program
    {
        static void Main()
        {
            Console.WriteLine("new virtual below the implementer: " + ((I)new D()).M());
            Console.WriteLine("override of the new slot: " + ((I)new E()).M());
            Console.WriteLine("override of the mapped slot: " + ((I)new F()).M());
            Console.WriteLine("sealed implementation, new virtual below: " + ((I)new F2()).M());
            Console.WriteLine("re-implementation picks the new slot: " + ((I)new Again()).M());
            Console.WriteLine("IA on C1: " + ((IA)new C1()).M() + ", IB on C1: " + ((IB)new C1()).M());
            Console.WriteLine("IA on C2: " + ((IA)new C2()).M() + ", IB on C2: " + ((IB)new C2()).M());
            Console.WriteLine("abstract mapping filled below: " + ((I)new Concrete()).M());
            B asBase = new E();
            Console.WriteLine("class call through B: " + asBase.M() + ", through D: " + ((D)asBase).M());
        }
    }
}
