// Virtual and interface dispatch by method table (ECMA-335 II.10.3) and interface map (II.12.2): new and newslot
// members do not override, explicit implementations stay with the class that declares them, re-implementation and
// overrides of inherited implementations apply, variance, generic virtual methods and generic bases.
// tests/test_images.c asks the loader's iron_type_find_implementation the same questions about this program.
using System;
using System.Collections.Generic;

namespace MethodTables
{
    class B
    {
        public virtual string M() { return "B.M"; }
        public virtual string V() { return "B.V"; }
    }

    class HidesM : B
    {
        public new string M() { return "HidesM.M"; }
    }

    class NewSlotV : B
    {
        public new virtual string V() { return "NewSlotV.V"; }
    }

    class OverridesNewSlot : NewSlotV
    {
        public override string V() { return "OverridesNewSlot.V"; }
    }

    sealed class HidesToString
    {
        public new string ToString() { return "hidden"; }
    }

    interface I
    {
        string M();
    }

    class ExplicitBase : I
    {
        string I.M() { return "ExplicitBase.I.M"; }
    }

    class PublicInDerived : ExplicitBase
    {
        public string M() { return "PublicInDerived.M"; }
    }

    class Reimplements : ExplicitBase, I
    {
        public string M() { return "Reimplements.M"; }
    }

    interface IA
    {
        string Foo();
    }

    interface IB
    {
        string Foo();
    }

    class TwoBase : IA
    {
        string IA.Foo() { return "TwoBase.IA.Foo"; }
    }

    class TwoDerived : TwoBase, IB
    {
        string IB.Foo() { return "TwoDerived.IB.Foo"; }
    }

    class CloneBase
    {
        public virtual object Clone() { return "CloneBase.Clone"; }
    }

    class CloneDerived : CloneBase, ICloneable
    {
        object ICloneable.Clone() { return "CloneDerived.ICloneable.Clone"; }
    }

    class ImplicitBase : I
    {
        public virtual string M() { return "ImplicitBase.M"; }
    }

    class OverridesImplicit : ImplicitBase
    {
        public override string M() { return "OverridesImplicit.M"; }
    }

    interface IOut<out T>
    {
        T Get();
    }

    class Producer : IOut<string>
    {
        public string Get() { return "Producer.Get"; }
    }

    class GenericBase
    {
        public virtual string G<T>() { return "GenericBase.G<" + typeof(T).Name + ">"; }
    }

    class GenericDerived : GenericBase
    {
        public override string G<T>() { return "GenericDerived.G<" + typeof(T).Name + ">"; }
    }

    class Box<T>
    {
        public virtual string Show(T value) { return "Box.Show"; }
    }

    class IntBox : Box<int>
    {
        public override string Show(int value) { return "IntBox.Show"; }
    }

    struct ValueImpl : I
    {
        public string M() { return "ValueImpl.M"; }
    }

    class ReverseComparer<T> : IComparer<T> where T : IComparable<T>
    {
        int IComparer<T>.Compare(T x, T y) { return y.CompareTo(x); }
    }

    abstract class Shape
    {
        public abstract string Name();
        public override string ToString() { return "Shape:" + Name(); }
    }

    sealed class Square : Shape
    {
        public override string Name() { return "Square"; }
    }

    class VariantBase : IOut<object>
    {
        public object Get() { return "VariantBase.Get"; }
    }

    class VariantDerived : VariantBase, IOut<string>
    {
        string IOut<string>.Get() { return "VariantDerived.IOut<string>.Get"; }
    }

    class ExplicitAndPublic : I
    {
        string I.M() { return "ExplicitAndPublic.I.M"; }
        public virtual string M() { return "ExplicitAndPublic.M"; }
    }

    class RelistsWithoutMethods : ExplicitAndPublic, I
    {
    }

    class ExpandBase<T>
    {
        public virtual string M() { return "ExpandBase.M"; }
    }

    // II.9.2: no finite set of instantiations; the loader refuses to make Expand<int> (tests/test_type_system.c).
    class Expand<T> : ExpandBase<Expand<Expand<T>>>
    {
    }

    static class Program
    {
        static void Main()
        {
            B hidesM = new HidesM();
            Console.WriteLine(hidesM.M());
            B newSlot = new NewSlotV();
            Console.WriteLine(newSlot.V() + " " + ((NewSlotV)newSlot).V());
            B overridesNewSlot = new OverridesNewSlot();
            Console.WriteLine(overridesNewSlot.V() + " " + ((NewSlotV)overridesNewSlot).V());
            object hidden = new HidesToString();
            Console.WriteLine(hidden.ToString().EndsWith("HidesToString"));
            Console.WriteLine(((I)new PublicInDerived()).M());
            Console.WriteLine(((I)new Reimplements()).M());
            Console.WriteLine(((IA)new TwoDerived()).Foo() + " " + ((IB)new TwoDerived()).Foo());
            CloneBase clone = new CloneDerived();
            Console.WriteLine(clone.Clone() + " " + ((ICloneable)clone).Clone());
            Console.WriteLine(((I)new OverridesImplicit()).M());
            IOut<object> producer = new Producer();
            Console.WriteLine(producer.Get());
            GenericBase generic = new GenericDerived();
            Console.WriteLine(generic.G<int>() + " " + generic.G<string>());
            Box<int> box = new IntBox();
            Console.WriteLine(box.Show(1));
            I value = new ValueImpl();
            Console.WriteLine(value.M());
            List<int> numbers = new List<int> { 1, 3, 2 };
            numbers.Sort(new ReverseComparer<int>());
            Console.WriteLine(numbers[0] + "," + numbers[1] + "," + numbers[2]);
            object square = new Square();
            Console.WriteLine(square.ToString());
            IOut<object> variantInDerived = new VariantDerived();
            Console.WriteLine(variantInDerived.Get());
            Console.WriteLine(((I)new RelistsWithoutMethods()).M() + " " + new RelistsWithoutMethods().M());
        }
    }
}
