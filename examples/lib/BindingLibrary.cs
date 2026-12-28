// A library for examples/AssemblyBindingTest.cs: its types are reached through an AssemblyRef and bound by probing the
// program's directory.
using System;
using System.Collections.Generic;

namespace BindingLibrary
{
    public interface IShape
    {
        double Area();
    }

    public class Greeter
    {
        public static int Created;

        public Greeter()
        {
            Created++;
        }

        public virtual string Greet(string name)
        {
            return "Hello, " + name + " from " + Hidden.Tag();
        }

        public class Nested
        {
            public string Name() { return "Greeter.Nested"; }
        }
    }

    public class Box<T>
    {
        private readonly List<T> items = new List<T>();

        public void Add(T item) { items.Add(item); }
        public int Count { get { return items.Count; } }
        public T First() { return items[0]; }
    }

    internal static class Hidden
    {
        public static string Tag() { return "BindingLibrary"; }
    }
}
