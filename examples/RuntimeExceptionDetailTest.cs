// Exceptions the runtime raises carry .NET's types, messages and properties: a covariant store into a
// multi-dimensional array, the TypeName of TypeInitializationException for plain, nested, generic and global types,
// and the cast message of an unbox to Nullable<T> from a box of another type.
using System;

namespace RuntimeDetails
{
    class Thrower
    {
        public static int Fail() { throw new InvalidOperationException("initializer"); }
    }

    class Plain
    {
        public static int F = Thrower.Fail();
    }

    class Outer
    {
        public class Nested
        {
            public static int F = Thrower.Fail();
        }

        public class GenericNested<T>
        {
            public static int F = Thrower.Fail();
        }
    }

    class Generic<T>
    {
        public static int F = Thrower.Fail();

        public class Inner
        {
            public static int F = Thrower.Fail();
        }
    }

    static class Program
    {
        static void Initializer(Func<int> access)
        {
            try
            {
                access();
                Console.WriteLine("no exception");
            }
            catch (TypeInitializationException e)
            {
                Console.WriteLine("[" + e.TypeName + "] " + e.Message + " inner: " + e.InnerException.Message);
            }
        }

        static void Main()
        {
            object[,] grid = new string[1, 1];
            try
            {
                grid[0, 0] = 3;
                Console.WriteLine("no exception");
            }
            catch (Exception e)
            {
                Console.WriteLine(e.GetType().FullName + ": " + e.Message);
            }
            grid[0, 0] = "fits";
            Console.WriteLine(grid[0, 0]);

            Initializer(() => Plain.F);
            Initializer(() => Outer.Nested.F);
            Initializer(() => Generic<string>.F);
            Initializer(() => Generic<int>.Inner.F);
            Initializer(() => Outer.GenericNested<long>.F);
            Initializer(() => GlobalType.F);
            Initializer(() => Generic<string>.F);

            object text = "s";
            try
            {
                int? value = (int?)text;
                Console.WriteLine("no exception " + value);
            }
            catch (InvalidCastException e)
            {
                Console.WriteLine(e.GetType().FullName + ": " + e.Message);
            }
            object boxed = 5;
            int? unboxed = (int?)boxed;
            Console.WriteLine(unboxed.Value);
        }
    }
}

class GlobalType
{
    public static int F = RuntimeDetails.Thrower.Fail();
}
