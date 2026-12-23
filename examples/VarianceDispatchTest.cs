using System;
using System.Collections.Generic;

interface IIn<in T>
{
    string Accept(T value);
    string Pair<U>(T value, U extra);
}

interface IOut<out T>
{
    T Produce();
}

class ObjectSink : IIn<object>
{
    public string Accept(object value) { return "sink took " + value; }
    public string Pair<U>(object value, U extra) { return "pair " + value + "/" + extra; }
}

class StringSource : IOut<string>
{
    public string Produce() { return "made"; }
}

class LengthComparer : IComparer<object>
{
    public int Compare(object x, object y) { return x.ToString().Length - y.ToString().Length; }
}

class VarianceDispatchTest
{
    static int Main()
    {
        IIn<string> sink = new ObjectSink();
        Console.WriteLine(sink.Accept("text"));
        Console.WriteLine(sink.Accept("again"));
        Console.WriteLine(sink.Pair<int>("first", 2));

        IOut<object> source = new StringSource();
        Console.WriteLine(source.Produce());

        IComparer<string> comparer = new LengthComparer();
        Console.WriteLine(comparer.Compare("aaa", "b") > 0);

        List<string> words = new List<string>();
        words.Add("x");
        words.Add("yy");
        IEnumerable<object> items = words;
        foreach (object item in items)
        {
            Console.WriteLine("item " + item);
        }
        return 0;
    }
}
