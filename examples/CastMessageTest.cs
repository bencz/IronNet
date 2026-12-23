using System;
using System.Collections.Generic;

class Outer
{
    public class Inner
    {
    }

    public class Box<T>
    {
        public class Item
        {
        }
    }
}

namespace NS
{
    class Deep<T>
    {
    }
}

class CastMessageTest
{
    static void Try(string label, Func<object> cast)
    {
        try
        {
            object result = cast();
            Console.WriteLine(label + ": " + (result != null));
        }
        catch (InvalidCastException exception)
        {
            Console.WriteLine(label + ": " + exception.Message);
        }
    }

    static int Main()
    {
        object number = 5;
        object text = "text";
        object list = new List<int>();
        object grid = new int[2, 3];
        object nested = new Outer.Inner();
        object enumerator = new List<string>().GetEnumerator();

        Try("int to string", () => (string)number);
        Try("int to long", () => (long)number);
        Try("string to int", () => (int)text);
        Try("list to string", () => (string)list);
        Try("list to dictionary", () => (Dictionary<string, int>)list);
        Try("grid to int[]", () => (int[])grid);
        Try("nested to string", () => (string)nested);
        Try("enumerator to string", () => (string)enumerator);
        Try("string[] to IList<int>", () => (IList<int>)(object)new string[0]);
        Try("list of nested to string", () => (string)(object)new List<Outer.Inner>());
        Try("nested array to string", () => (string)(object)new Outer.Inner[1]);
        Try("generic nested to string", () => (string)(object)new Outer.Box<Outer.Inner>());
        Try("nested in generic to string", () => (string)(object)new Outer.Box<int>.Item());
        Try("deep to string", () => (string)(object)new NS.Deep<Outer.Inner[]>());
        Try("string to deep", () => (NS.Deep<Outer.Inner>)(object)"x");
        return 0;
    }
}
