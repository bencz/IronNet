using System;
using System.Linq;
using System.Reflection;
using System.Runtime.CompilerServices;

// Member lookup across a hierarchy against .NET: GetMethods leaves out only base virtual methods a derived class
// overrides (methods hidden with new, new slots and statics stay), fields are never hidden, properties are hidden by
// name and signature, GetMethod picks the most derived of methods with one signature, and the type initializer is a
// static constructor: GetConstructors and TypeInitializer list it, Invoke runs it once as RunClassConstructor does, and
// a failed one throws its TypeInitializationException again.
class ReflectionHidingTest
{
    class B
    {
        public int F = 1;
        public void M() { }
        public virtual void V() { }
        public virtual void W() { }
        public static void S() { }
        public int P { get; set; }
        public virtual int Q { get; set; }
    }

    class D : B
    {
        public new int F = 2;
        public new void M() { }
        public override void V() { }
        public new virtual void W() { }
        public new static void S() { }
        public new int P { get; set; }
        public override int Q { get; set; }
    }

    class E : D
    {
        public override void W() { }
    }

    class St
    {
        static St() { }
        public St() { }
        private St(int x) { }
    }

    class Q
    {
        static int n;
        static Q() { n++; Console.WriteLine("Q.cctor " + n); }
        public static int N => n;
    }

    class Bad
    {
        static Bad() { throw new InvalidOperationException("bad"); }
        public static int X = 1;
    }

    static string List(MemberInfo[] members)
    {
        return string.Join(",", members.Where(m => m.DeclaringType != typeof(object)).Select(m => m.DeclaringType.Name + "." + m.Name).OrderBy(x => x, StringComparer.Ordinal));
    }

    static void Report(Action action)
    {
        try
        {
            action();
        }
        catch (Exception e)
        {
            Console.WriteLine(e.GetType().Name + ": " + e.Message + (e.InnerException != null ? " / " + e.InnerException.GetType().Name + ": " + e.InnerException.Message : ""));
        }
    }

    static void Main()
    {
        BindingFlags all = BindingFlags.Instance | BindingFlags.Static | BindingFlags.Public | BindingFlags.NonPublic;
        Console.WriteLine(List(typeof(D).GetMethods()));
        Console.WriteLine(List(typeof(E).GetMethods()));
        Console.WriteLine(List(typeof(D).GetMethods(BindingFlags.Public | BindingFlags.Static | BindingFlags.FlattenHierarchy)));
        Console.WriteLine(List(typeof(D).GetFields()));
        Console.WriteLine(List(typeof(D).GetProperties()));
        Console.WriteLine(List(typeof(St).GetConstructors(all)) + " | " + List(typeof(St).GetConstructors()) + " | " +
                          List(typeof(St).GetConstructors(BindingFlags.Static | BindingFlags.NonPublic)) + " | " + List(typeof(St).GetConstructors(BindingFlags.Static | BindingFlags.Public)));
        Console.WriteLine(typeof(D).GetMethod("M").DeclaringType.Name + " " + typeof(D).GetMethod("W").DeclaringType.Name + " " + typeof(E).GetMethod("W").DeclaringType.Name + " " +
                          typeof(D).GetProperty("P").DeclaringType.Name + " " + typeof(D).GetField("F").DeclaringType.Name + " " + typeof(D).GetMethod("S").DeclaringType.Name);
        Console.WriteLine(typeof(D).GetMethod("V").DeclaringType.Name + " " + typeof(D).GetField("F").GetValue(new D()) + " " + typeof(B).GetField("F").GetValue(new D()));

        ConstructorInfo initializer = typeof(Q).TypeInitializer;
        Console.WriteLine(initializer.Name + " " + initializer.IsStatic + " " + initializer.IsPrivate + " " + initializer.GetType().IsSubclassOf(typeof(ConstructorInfo)));
        Console.WriteLine(initializer.Invoke(null, null) == null);
        initializer.Invoke(null, null);
        Console.WriteLine(Q.N);
        Report(() => initializer.Invoke(null));
        Report(() => initializer.Invoke(null, new object[1]));
        RuntimeHelpers.RunClassConstructor(typeof(Q).TypeHandle);
        Report(() => RuntimeHelpers.RunClassConstructor(typeof(Bad).TypeHandle));
        Report(() => RuntimeHelpers.RunClassConstructor(typeof(Bad).TypeHandle));
        Report(() => typeof(Bad).TypeInitializer.Invoke(null, null));
        Report(() => RuntimeHelpers.RunClassConstructor(default(RuntimeTypeHandle)));
        Console.WriteLine((typeof(ReflectionHidingTest).TypeInitializer == null) + " " + (Type.GetTypeFromHandle(typeof(Q).TypeHandle) == typeof(Q)) + " " +
                          (Type.GetTypeFromHandle(default(RuntimeTypeHandle)) == null) + " " + (Type.GetTypeHandle("s").Value == typeof(string).TypeHandle.Value));
        Report(() => Type.GetTypeHandle(null));
    }
}
