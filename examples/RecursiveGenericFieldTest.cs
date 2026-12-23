using System;
using System.Reflection;

class Node<T>
{
    // Each instantiation names a deeper one: Node<int> holds Node<Node<int>>, which holds Node<Node<Node<int>>>, ...
    public Node<Node<T>> Next;
    public T Value;
}

class Pair<T>
{
    public Pair<T> Self;
    public Pair<Pair<T>> Nested;
}

struct Wrapper<T>
{
    public Node<Wrapper<T>> Link;
    public int Count;
}

class RecursiveGenericFieldTest
{
    static int Main()
    {
        Node<int> node = new Node<int>();
        node.Value = 7;
        Console.WriteLine("value: " + node.Value);
        Console.WriteLine("next is null: " + (node.Next == null));

        node.Next = new Node<Node<int>>();
        node.Next.Value = node;
        Console.WriteLine("round trip: " + node.Next.Value.Value);

        FieldInfo field = typeof(Node<int>).GetField("Next");
        Console.WriteLine("field type is generic: " + field.FieldType.IsGenericType);
        Console.WriteLine("field type argument: " + field.FieldType.GetGenericArguments()[0].GetGenericArguments()[0].Name);

        Pair<string> pair = new Pair<string>();
        pair.Self = pair;
        pair.Nested = new Pair<Pair<string>>();
        pair.Nested.Self = pair.Nested;
        Console.WriteLine("self: " + (pair.Self == pair) + ", nested self: " + (pair.Nested.Self == pair.Nested));

        Wrapper<long> wrapper = new Wrapper<long>();
        wrapper.Count = 3;
        wrapper.Link = new Node<Wrapper<long>>();
        wrapper.Link.Value = wrapper;
        Console.WriteLine("wrapper: " + wrapper.Link.Value.Count);
        return 0;
    }
}
