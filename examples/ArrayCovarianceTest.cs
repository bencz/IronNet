using System;
using System.Collections.Generic;

class Animal { }

class Dog : Animal { }

class Puppy : Dog { }

class ArrayCovarianceTest
{
    static void StoreAnimal(Animal[] array, Animal value)
    {
        array[0] = value;
    }

    static void StoreType(object[] array, Type value)
    {
        array[0] = value;
    }

    static void TryStore(string name, Animal[] array, Animal value)
    {
        try
        {
            StoreAnimal(array, value);
            Console.WriteLine(name + ": stored " + (array[0] == null ? "null" : array[0].GetType().Name));
        }
        catch (ArrayTypeMismatchException exception)
        {
            Console.WriteLine(name + ": " + exception.GetType().Name);
        }
    }

    static void TryStoreType(string name, object[] array, Type value)
    {
        try
        {
            StoreType(array, value);
            Console.WriteLine(name + ": stored " + array[0]);
        }
        catch (ArrayTypeMismatchException exception)
        {
            Console.WriteLine(name + ": " + exception.GetType().Name);
        }
    }

    static int Main()
    {
        TryStore("dog into Dog[]", new Dog[1], new Dog());
        TryStore("puppy into Dog[]", new Dog[1], new Puppy());
        TryStore("animal into Dog[]", new Dog[1], new Animal());
        TryStore("dog into Puppy[]", new Puppy[1], new Dog());
        TryStore("null into Puppy[]", new Puppy[1], null);
        TryStore("dog into Animal[]", new Animal[1], new Dog());
        TryStoreType("type into string[]", new string[1], typeof(int));
        TryStoreType("type into Type[]", new Type[1], typeof(int));
        TryStoreType("type into object[]", new object[1], typeof(string));

        object strings = new string[] { "a", "b" };
        object ints = new int[] { 1 };

        Console.WriteLine("string[] is IList<object>: " + (strings is IList<object>));
        Console.WriteLine("string[] is ICollection<IComparable>: " + (strings is ICollection<IComparable>));
        Console.WriteLine("int[] is IList<object>: " + (ints is IList<object>));
        Console.WriteLine("int[] is IList<int>: " + (ints is IList<int>));

        IList<object> list = (IList<object>)strings;
        Console.WriteLine("count: " + list.Count + ", first: " + list[0] + ", index of b: " + list.IndexOf("b"));
        list[1] = "c";
        Console.WriteLine("after store: " + ((string[])strings)[1]);

        try
        {
            list[0] = 42;
            Console.WriteLine("stored an int into a string[]");
        }
        catch (ArrayTypeMismatchException exception)
        {
            Console.WriteLine("wrong element type: " + exception.GetType().Name);
        }

        object[] covariant = new string[] { "x" };
        try
        {
            ref object slot = ref covariant[0];
            Console.WriteLine("reference to a covariant element: " + slot);
        }
        catch (ArrayTypeMismatchException exception)
        {
            Console.WriteLine("reference to a covariant element: " + exception.GetType().Name);
        }
        object[] exact = new object[] { "y" };
        ref object exactSlot = ref exact[0];
        exactSlot = 7;
        Console.WriteLine("reference to an exact element: " + exact[0]);

        try
        {
            list.Add("d");
        }
        catch (NotSupportedException exception)
        {
            Console.WriteLine("add: " + exception.Message);
        }
        return 0;
    }
}
