// Type identity is structural, and types load in levels: nested types of the same simple name stay distinct, a type
// named like a generic parameter is not one, self-referential constraints and statics load, a generic definition has a
// base over its own parameters, and a generic struct keeps its ClassLayout size.
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;

struct T
{
    public int Value;
}

class Holder<T>
{
    public event Action<T> Changed;

    public void Raise(T value)
    {
        if (Changed != null)
        {
            Changed(value);
        }
    }
}

class Outer
{
    public class Entry
    {
        public string Name = "Outer.Entry";
    }

    public List<Entry> Items = new List<Entry>();
}

class Other
{
    public class Entry
    {
        public string Name = "Other.Entry";
    }

    public List<Entry> Items = new List<Entry>();
}

abstract class Base<TSelf> where TSelf : Base<TSelf>
{
    public abstract string Describe();

    public TSelf Self()
    {
        return (TSelf)this;
    }
}

sealed class Foo : Base<Foo>
{
    public override string Describe()
    {
        return "Foo";
    }
}

interface INode<TNode> where TNode : INode<TNode>
{
    TNode Next { get; }
}

sealed class Node : INode<Node>
{
    public Node Next { get { return null; } }
}

interface ISelf<TSelf> where TSelf : ISelf<TSelf>
{
}

struct SelfValue : ISelf<SelfValue>
{
    public int Value;
}

class Sorted<TItem> where TItem : IComparable<TItem>
{
    public readonly List<TItem> Items = new List<TItem>();

    public void Add(TItem item)
    {
        int index = 0;
        while (index < Items.Count && Items[index].CompareTo(item) < 0)
        {
            index++;
        }
        Items.Insert(index, item);
    }
}

sealed class MyKey : IComparable<MyKey>
{
    public static Sorted<MyKey> All = new Sorted<MyKey>();

    public readonly int Id;

    public MyKey(int id)
    {
        Id = id;
    }

    public int CompareTo(MyKey other)
    {
        return Id.CompareTo(other.Id);
    }
}

struct Wide
{
    public static StaticHolder Owner;
    public long A, B, C, D;
}

class StaticHolder
{
    public static Wide Value;
}

class Gen<TItem>
{
}

class Derived<U> : Gen<U[]>
{
}

[StructLayout(LayoutKind.Sequential, Size = 64)]
struct Padded<TValue>
{
    public TValue Value;
}

static class Program
{
    static string Use<TSelf>(TSelf value) where TSelf : ISelf<TSelf>
    {
        return typeof(TSelf).Name + " " + value.GetType().GetInterfaces().Length;
    }

    static unsafe int PaddedSize()
    {
        return sizeof(Padded<int>);
    }

    static void Main()
    {
        Outer outer = new Outer();
        Other other = new Other();
        outer.Items.Add(new Outer.Entry());
        other.Items.Add(new Other.Entry());
        Console.WriteLine(outer.Items[0].Name + " " + other.Items[0].Name);
        Console.WriteLine(typeof(List<Outer.Entry>) == typeof(List<Other.Entry>));
        Console.WriteLine(outer.Items.GetType().GetGenericArguments()[0].FullName);
        Console.WriteLine(other.Items.GetType().GetGenericArguments()[0].FullName);

        Holder<int> holder = new Holder<int>();
        int seen = 0;
        holder.Changed += value => seen = value;
        holder.Raise(5);
        Console.WriteLine(seen);
        global::T plain = new global::T();
        plain.Value = 7;
        Console.WriteLine(plain.Value);
        Type argument = typeof(Action<global::T>).GetGenericArguments()[0];
        Console.WriteLine(argument.IsGenericParameter + " " + typeof(Action<global::T>).ContainsGenericParameters + " " + argument.FullName);
        Console.WriteLine(typeof(Action<global::T>) == typeof(Holder<>).GetGenericArguments()[0]);

        Foo foo = new Foo();
        Console.WriteLine(foo.Self().Describe() + " " + typeof(Foo).BaseType);
        Node node = new Node();
        Console.WriteLine((node.Next == null) + " " + typeof(INode<Node>).IsAssignableFrom(typeof(Node)));

        SelfValue self = new SelfValue();
        self.Value = 4;
        Console.WriteLine(Use(self) + " " + self.Value);

        MyKey.All.Add(new MyKey(3));
        MyKey.All.Add(new MyKey(1));
        MyKey.All.Add(new MyKey(2));
        Console.WriteLine(MyKey.All.Items[0].Id + "," + MyKey.All.Items[1].Id + "," + MyKey.All.Items[2].Id);

        StaticHolder.Value.A = 1;
        StaticHolder.Value.B = 2;
        StaticHolder.Value.C = 3;
        StaticHolder.Value.D = 42;
        Wide.Owner = new StaticHolder();
        Console.WriteLine(StaticHolder.Value.A + StaticHolder.Value.B + StaticHolder.Value.C + StaticHolder.Value.D + " " + (Wide.Owner != null));

        Console.WriteLine(typeof(Derived<>).BaseType.IsGenericType + " " + typeof(Derived<int>).BaseType);
        Console.WriteLine(PaddedSize());

        Console.WriteLine(typeof(int[]) == typeof(int).MakeArrayType());
        Console.WriteLine(typeof(int[,]) == typeof(int).MakeArrayType(2));
        Console.WriteLine(typeof(List<int>).Name + " " + typeof(List<int>));
        Console.WriteLine(typeof(Dictionary<string, List<int>>));
    }
}
