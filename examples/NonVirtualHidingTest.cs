using System;
using System.Collections;

interface INamed
{
    string Name();
}

class ExplicitBase : INamed
{
    string INamed.Name() { return "base explicit"; }
}

class HidingDerived : ExplicitBase
{
    public string Name() { return "derived non-virtual"; }
}

class VirtualBase
{
    public virtual string Describe() { return "base virtual"; }
}

class NewDerived : VirtualBase
{
    public new string Describe() { return "derived new"; }
}

class SlotBase
{
    public virtual string Speak() { return "slot base"; }
}

class SlotNew : SlotBase
{
    public new virtual string Speak() { return "slot new"; }
}

class SlotOverride : SlotNew
{
    public override string Speak() { return "slot override"; }
}

class PrivateBase
{
    public virtual string Hidden() { return "private base"; }
    public string CallHidden() { return Hidden(); }
}

class PrivateDerived : PrivateBase
{
    private new string Hidden() { return "private derived"; }
    public string Own() { return Hidden(); }
}

interface INotifier
{
    event EventHandler Changed;
}

// The explicit event forwards to the class's own protected virtual event of the same name.
class Notifier : INotifier
{
    protected virtual event EventHandler Changed;

    event EventHandler INotifier.Changed
    {
        add { Changed += value; }
        remove { Changed -= value; }
    }

    public void Raise()
    {
        EventHandler handler = Changed;
        if (handler != null)
        {
            handler(this, EventArgs.Empty);
        }
    }
}

class People : CollectionBase
{
    public int Add(string name) { return List.Add(name); }
    public string this[int index] { get { return (string)List[index]; } }
}

class NonVirtualHidingTest
{
    static int Main()
    {
        HidingDerived derived = new HidingDerived();
        Console.WriteLine("through the interface: " + ((INamed)derived).Name());
        Console.WriteLine("through the class: " + derived.Name());

        NewDerived hidden = new NewDerived();
        Console.WriteLine("through the base: " + ((VirtualBase)hidden).Describe());
        Console.WriteLine("through the derived: " + hidden.Describe());

        SlotOverride slot = new SlotOverride();
        Console.WriteLine("newslot through the base: " + ((SlotBase)slot).Speak());
        Console.WriteLine("newslot through the new slot: " + ((SlotNew)slot).Speak());
        Console.WriteLine("private does not override: " + new PrivateDerived().CallHidden() + ", own: " + new PrivateDerived().Own());

        Notifier notifier = new Notifier();
        ((INotifier)notifier).Changed += (sender, arguments) => Console.WriteLine("event raised through the interface");
        notifier.Raise();

        People people = new People();
        people.Add("ada");
        people.Add("alan");
        Console.WriteLine("typed collection: " + people[0] + ", " + people[1] + ", count " + people.Count);
        return 0;
    }
}
