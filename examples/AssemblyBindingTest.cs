// A program that uses a library of its own (examples/lib/BindingLibrary.cs): the AssemblyRef binds to the file beside
// the program, its types load from it, and a class of the program can derive from one of the library and implement
// one of its interfaces.
using System;
using BindingLibrary;

class LoudGreeter : Greeter
{
    public override string Greet(string name)
    {
        return base.Greet(name).ToUpperInvariant();
    }
}

class Square : IShape
{
    public double Area() { return 4.0; }
}

static class Program
{
    static void Main()
    {
        Greeter plain = new Greeter();
        Greeter loud = new LoudGreeter();
        Console.WriteLine(plain.Greet("plain"));
        Console.WriteLine(loud.Greet("loud"));
        Console.WriteLine(Greeter.Created);
        Console.WriteLine(new Greeter.Nested().Name());
        Box<string> box = new Box<string>();
        box.Add("first");
        box.Add("second");
        Console.WriteLine(box.Count + " " + box.First());
        IShape shape = new Square();
        Console.WriteLine(shape.Area());
        Console.WriteLine(typeof(Greeter).Assembly.GetName().Name);
    }
}
