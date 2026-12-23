using System;
using System.Reflection;
using System.Runtime.CompilerServices;

// MethodBase.Invoke and Delegate.DynamicInvoke against .NET: argument conversion (enums and their underlying types,
// primitive widening, null for value types and Nullable), byref arguments written back, the target checks, parameter
// counts, open generic methods, exceptions of the callee wrapped in TargetInvocationException, void results, and
// constructors invoked to create an object or on an existing one (abstract, static, interface and open generic types
// included, and type initializers, which run once).
class MethodInvokeTest
{
    enum E { A = 1, B = 2 }

    abstract class Abstract
    {
        public Abstract() { }
        public Abstract(int x) { }
    }

    class Open<T>
    {
        public Open() { }
        public static int M() => 1;
    }

    static class StaticClass
    {
        static StaticClass() { Console.WriteLine("StaticClass.cctor"); }
        public static int X = 1;
    }

    abstract class AbstractBase
    {
        public int V;
        public AbstractBase() { V = 42; }
    }

    class Derived : AbstractBase
    {
        public Derived() { V = 1; }
    }

    abstract class AbstractOpen<T>
    {
        static AbstractOpen() { Console.WriteLine("AbstractOpen.cctor " + typeof(T)); }
        public AbstractOpen() { }
    }

    interface IWithInitializer
    {
        static IWithInitializer() { Console.WriteLine("IWithInitializer.cctor"); }
        static int Y = 3;
        static int Get() => Y;
    }

    class Throwing
    {
        public Throwing() { throw new FormatException("ctor"); }
    }

    class C
    {
        public static long L(long x) => x;
        public static double Dd(double x) => x;
        public static int I(int x) => x;
        public static E En(E e) => e;
        public static char Ch(char c) => c;
        public static object O(object o) => o;
        public static int? N(int? n) => n;
        public static float F(float f) => f;
        public static short S(short s) => s;
        public static ulong U(ulong u) => u;
        public static void V() { }
        public static void R(ref int x) { x++; }
        public int Inst() => 1;
        public int v = 5;
        public int Add(int x) => v + x;
        public static int Boom(int x) => throw new InvalidOperationException("boom");
        public static void Throw() => throw new FormatException("f");
    }

    static void T(string label, MethodBase method, object target, params object[] args)
    {
        try
        {
            object r = method.Invoke(target, args);
            Console.WriteLine(label + " -> " + (r == null ? "null" : r.GetType().Name + ":" + r));
        }
        catch (Exception e)
        {
            Console.WriteLine(label + " !! " + Describe(e));
        }
    }

    static string Describe(Exception e)
    {
        return e.GetType().Name + ": " + e.Message + (e.InnerException != null ? " / " + e.InnerException.GetType().Name + ": " + e.InnerException.Message : "");
    }

    static void Main()
    {
        Type c = typeof(C);
        T("int->long", c.GetMethod("L"), null, 5);
        T("byte->long", c.GetMethod("L"), null, (byte)5);
        T("char->long", c.GetMethod("L"), null, 'a');
        T("int->double", c.GetMethod("Dd"), null, 5);
        T("long->double", c.GetMethod("Dd"), null, 5L);
        T("float->double", c.GetMethod("Dd"), null, 1.5f);
        T("char->double", c.GetMethod("Dd"), null, 'b');
        T("long->int", c.GetMethod("I"), null, 5L);
        T("E->int", c.GetMethod("I"), null, E.B);
        T("int->E", c.GetMethod("En"), null, 2);
        T("int->char", c.GetMethod("Ch"), null, 65);
        T("byte->char", c.GetMethod("Ch"), null, (byte)65);
        T("char->int", c.GetMethod("I"), null, 'A');
        T("int->short", c.GetMethod("S"), null, 1);
        T("byte->short", c.GetMethod("S"), null, (byte)1);
        T("sbyte->ulong", c.GetMethod("U"), null, (sbyte)1);
        T("uint->ulong", c.GetMethod("U"), null, 1u);
        T("int->float", c.GetMethod("F"), null, 3);
        T("ulong->float", c.GetMethod("F"), null, 3ul);
        T("double->float", c.GetMethod("F"), null, 3.0);
        T("int->int?", c.GetMethod("N"), null, 4);
        T("null->int?", c.GetMethod("N"), null, new object[] { null });
        T("null->int", c.GetMethod("I"), null, new object[] { null });
        T("str->int", c.GetMethod("I"), null, "x");
        T("str->obj", c.GetMethod("O"), null, "x");
        T("E->long", c.GetMethod("L"), null, E.A);
        T("bool->int", c.GetMethod("I"), null, true);
        T("void", c.GetMethod("V"), null);
        T("void nullargs", c.GetMethod("V"), null, null);
        T("count", c.GetMethod("V"), null, 1);
        T("count2", c.GetMethod("I"), null);

        object[] byref = { 41 };
        T("ref", c.GetMethod("R"), null, byref);
        Console.WriteLine(byref[0]);
        object[] byrefWiden = { (short)41 };
        T("ref widen", c.GetMethod("R"), null, byrefWiden);
        Console.WriteLine(byrefWiden[0] + " " + byrefWiden[0].GetType().Name);
        object[] byrefNull = { null };
        T("ref null", c.GetMethod("R"), null, byrefNull);
        Console.WriteLine(byrefNull[0]);

        T("inst null", c.GetMethod("Inst"), null);
        T("inst wrong", c.GetMethod("Inst"), "s");
        T("inst ok", c.GetMethod("Inst"), new C());
        T("static with target", c.GetMethod("V"), "s");
        T("throw", c.GetMethod("Throw"), null);
        T("open generic", typeof(Open<>).GetMethod("M"), null);
        T("closed generic", typeof(Open<int>).GetMethod("M"), null);
        T("ctor", c.GetConstructor(Type.EmptyTypes), null);
        T("ctor count", c.GetConstructor(Type.EmptyTypes), null, 1);
        T("ctor on existing", c.GetConstructor(Type.EmptyTypes), new C());

        Func<object>[] constructions =
        {
            () => typeof(ArgumentException).GetConstructor(new[] { typeof(string) }).Invoke(new object[] { "m" }),
            () => typeof(ArgumentException).GetConstructor(new[] { typeof(string) }).Invoke(new object[] { 1 }),
            () => typeof(ArgumentException).GetConstructor(new[] { typeof(string) }).Invoke(new object[0]),
            () => typeof(ArgumentException).GetConstructor(new[] { typeof(string) }).Invoke(null),
            () => typeof(Throwing).GetConstructor(Type.EmptyTypes).Invoke(null),
            () => typeof(Abstract).GetConstructor(Type.EmptyTypes).Invoke(null),
            () => typeof(Abstract).GetConstructor(new[] { typeof(int) }).Invoke(new object[0]),
            () => typeof(Open<>).GetConstructor(Type.EmptyTypes).Invoke(null),
            () => typeof(Open<int>).GetConstructor(Type.EmptyTypes).Invoke(null),
            () => typeof(StaticClass).TypeInitializer.Invoke(null, null) ?? "initializer ran",
            () => typeof(StaticClass).TypeInitializer.Invoke(null),
            () => typeof(AbstractOpen<>).GetConstructor(Type.EmptyTypes).Invoke(null),
            () => typeof(AbstractOpen<>).TypeInitializer.Invoke(null, null),
            () => typeof(IWithInitializer).TypeInitializer.Invoke(null),
            () => typeof(IWithInitializer).TypeInitializer.Invoke(null, null) ?? "interface initializer ran",
            () => { RuntimeHelpers.RunClassConstructor(typeof(AbstractOpen<>).TypeHandle); return "open initializer skipped"; },
            () => { Derived derived = new Derived(); typeof(AbstractBase).GetConstructor(Type.EmptyTypes).Invoke(derived, null); return derived.V; },
        };
        foreach (Func<object> construct in constructions)
        {
            try
            {
                Console.WriteLine("new " + construct());
            }
            catch (Exception e)
            {
                Console.WriteLine("new !! " + Describe(e));
            }
        }

        Func<int, int> boom = C.Boom;
        Func<int, int> closedOverNull = (Func<int, int>)Delegate.CreateDelegate(typeof(Func<int, int>), null, c.GetMethod("Add"));
        Func<int, int> square = x => x * x;
        Func<int, int> multicast = (Func<int, int>)Delegate.Combine(square, (Func<int, int>)(x => x + 1));
        Func<object>[] dynamicInvocations =
        {
            () => boom.DynamicInvoke(1),
            () => closedOverNull.DynamicInvoke(1),
            () => boom.DynamicInvoke(),
            () => boom.DynamicInvoke("x"),
            () => square.DynamicInvoke(7),
            () => ((Action)(() => { })).DynamicInvoke((object[])null),
            () => multicast.DynamicInvoke(3),
        };
        foreach (Func<object> invoke in dynamicInvocations)
        {
            try
            {
                object r = invoke();
                Console.WriteLine("dynamic " + (r ?? "null"));
            }
            catch (Exception e)
            {
                Console.WriteLine("dynamic !! " + Describe(e));
            }
        }
        try
        {
            closedOverNull(1);
        }
        catch (NullReferenceException)
        {
            Console.WriteLine("direct NullReferenceException");
        }
        Console.WriteLine(new Open<int>().ToString() + " " + new KeyValuePairLike<string, int>().ToString());
    }

    struct KeyValuePairLike<K, V>
    {
    }
}
