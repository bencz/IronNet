using System;
using System.Reflection;

// Delegate.CreateDelegate and MethodInfo.CreateDelegate against .NET: every binding shape of II.14.6 (open and closed
// static, open and closed instance, closed over null, virtual targets, value-type owners), the restrictions of each
// overload family (open only, closed only, by name with the exact signature, case-insensitive lookup, base types),
// relaxed signatures, and the failures with and without throwOnBindFailure. Each delegate runs through DynamicInvoke.
class DelegateCreateTest
{
    delegate int IntFn(int x);
    delegate int OpenInst(C c, int x);
    delegate int OpenStruct(ref S s, int x);
    delegate object ObjFn(string s);
    delegate string StrFn(object o);
    delegate void Act();
    delegate int NoArg();
    delegate long LongFn(int x);

    class C
    {
        public int v;
        public C(int v) { this.v = v; }
        public int Add(int x) => v + x;
        public virtual int Virt(int x) => x * 2;
        public static int Twice(int x) => 2 * x;
        public static int Sum(C c, int x) => (c == null ? -100 : c.v) + x;
        public static string Echo(object o) => "echo:" + o;
        public string Name(object o) => "name" + v + o;
        private int Hidden(int x) => -x;
        public static int add(int x) => x + 1000;
        public static int G<T>(int x) => x + 7;
        public int NoArgs() => v;
        public static string IsNull(string s) => s == null ? "null" : s;
        public int UseHidden() => Hidden(0);
    }

    class D : C
    {
        public D() : base(5) { }
        public override int Virt(int x) => x * 3;
    }

    struct S
    {
        public int v;
        public int Get(int x) => v + x;
    }

    static void T(string label, Func<Delegate> create)
    {
        try
        {
            Delegate d = create();
            if (d == null)
            {
                Console.WriteLine(label + ": null");
                return;
            }
            object r;
            try
            {
                r = d.DynamicInvoke(Args(d));
            }
            catch (TargetInvocationException e)
            {
                r = "TIE:" + e.InnerException.GetType().Name;
            }
            Console.WriteLine(label + ": " + d.GetType().Name + " " + d.Method.Name + " target=" + (d.Target == null ? "null" : d.Target.GetType().Name) + " -> " + r);
        }
        catch (Exception e)
        {
            Console.WriteLine(label + ": " + e.GetType().Name + ": " + e.Message);
        }
    }

    static object[] Args(Delegate d)
    {
        ParameterInfo[] parameters = d.GetType().GetMethod("Invoke").GetParameters();
        object[] args = new object[parameters.Length];
        for (int i = 0; i < parameters.Length; i++)
        {
            Type t = parameters[i].ParameterType;
            args[i] = t == typeof(int) ? 10 : t == typeof(C) ? new C(1) : t == typeof(S).MakeByRefType() ? new S { v = 3 } : t == typeof(string) ? "s" : t == typeof(object) ? (object)"o" : null;
        }
        return args;
    }

    static void Main()
    {
        Type c = typeof(C);
        MethodInfo add = c.GetMethod("Add"), twice = c.GetMethod("Twice"), sum = c.GetMethod("Sum"), virt = c.GetMethod("Virt"), echo = c.GetMethod("Echo"), name = c.GetMethod("Name");
        T("open static", () => Delegate.CreateDelegate(typeof(IntFn), twice));
        T("open static v2", () => Delegate.CreateDelegate(typeof(IntFn), null, twice));
        T("open static v2 target", () => Delegate.CreateDelegate(typeof(IntFn), new C(1), twice));
        T("open static v2 target nothrow", () => Delegate.CreateDelegate(typeof(IntFn), new C(1), twice, false));
        T("closed instance", () => Delegate.CreateDelegate(typeof(IntFn), new C(4), add));
        T("closed instance null", () => Delegate.CreateDelegate(typeof(IntFn), null, add));
        T("closed instance v1", () => Delegate.CreateDelegate(typeof(IntFn), add));
        T("closed instance v1 nothrow", () => Delegate.CreateDelegate(typeof(IntFn), add, false));
        T("closed virtual", () => Delegate.CreateDelegate(typeof(IntFn), new D(), virt));
        T("open instance", () => Delegate.CreateDelegate(typeof(OpenInst), add));
        T("open instance v2", () => Delegate.CreateDelegate(typeof(OpenInst), null, add));
        T("open virtual", () => Delegate.CreateDelegate(typeof(OpenInst), virt));
        T("open struct", () => Delegate.CreateDelegate(typeof(OpenStruct), typeof(S).GetMethod("Get")));
        T("closed static", () => Delegate.CreateDelegate(typeof(IntFn), new C(9), sum));
        T("closed static null", () => Delegate.CreateDelegate(typeof(IntFn), null, sum));
        T("closed static v1", () => Delegate.CreateDelegate(typeof(IntFn), sum));
        T("closed static wrong target", () => Delegate.CreateDelegate(typeof(IntFn), "str", sum));
        T("closed static string null", () => Delegate.CreateDelegate(typeof(NoArg), null, c.GetMethod("IsNull")));
        T("closed string", () => Delegate.CreateDelegate(typeof(Func<string>), "abc", c.GetMethod("IsNull")));
        T("closed string null", () => Delegate.CreateDelegate(typeof(Func<string>), null, c.GetMethod("IsNull")));
        T("contravariant", () => Delegate.CreateDelegate(typeof(ObjFn), echo));
        T("covariant", () => Delegate.CreateDelegate(typeof(StrFn), echo));
        T("value mismatch", () => Delegate.CreateDelegate(typeof(LongFn), twice));
        T("value mismatch nothrow", () => Delegate.CreateDelegate(typeof(LongFn), twice, false));
        T("count mismatch", () => Delegate.CreateDelegate(typeof(Act), twice));
        T("not delegate", () => Delegate.CreateDelegate(typeof(string), twice));
        T("delegate base", () => Delegate.CreateDelegate(typeof(MulticastDelegate), twice));
        T("open generic delegate", () => Delegate.CreateDelegate(typeof(Func<,>), twice));
        T("generic method def", () => Delegate.CreateDelegate(typeof(IntFn), c.GetMethod("G")));
        T("generic method inst", () => Delegate.CreateDelegate(typeof(IntFn), c.GetMethod("G").MakeGenericMethod(typeof(string))));
        T("null type", () => Delegate.CreateDelegate(null, twice));
        T("null method", () => Delegate.CreateDelegate(typeof(IntFn), (MethodInfo)null));
        T("null method v2", () => Delegate.CreateDelegate(typeof(IntFn), null, (MethodInfo)null));
        T("mi.CreateDelegate", () => twice.CreateDelegate(typeof(IntFn)));
        T("mi.CreateDelegate target", () => add.CreateDelegate(typeof(IntFn), new C(2)));
        T("mi.CreateDelegate closed v1", () => add.CreateDelegate(typeof(IntFn)));
        T("name instance", () => Delegate.CreateDelegate(typeof(IntFn), new C(3), "Add"));
        T("name instance case", () => Delegate.CreateDelegate(typeof(IntFn), new C(3), "add"));
        T("name instance ignorecase", () => Delegate.CreateDelegate(typeof(IntFn), new C(3), "ADD", true));
        T("name private", () => Delegate.CreateDelegate(typeof(IntFn), new C(3), "Hidden"));
        T("name inherited", () => Delegate.CreateDelegate(typeof(IntFn), new D(), "Add"));
        T("name virtual", () => Delegate.CreateDelegate(typeof(IntFn), new D(), "Virt"));
        T("name static on instance", () => Delegate.CreateDelegate(typeof(IntFn), new C(3), "Twice"));
        T("name missing", () => Delegate.CreateDelegate(typeof(IntFn), new C(3), "Nope"));
        T("name missing nothrow", () => Delegate.CreateDelegate(typeof(IntFn), new C(3), "Nope", false, false));
        T("name relaxed", () => Delegate.CreateDelegate(typeof(ObjFn), new C(3), "Name"));
        T("name exact", () => Delegate.CreateDelegate(typeof(Func<object, string>), new C(3), "Name"));
        T("name null target", () => Delegate.CreateDelegate(typeof(IntFn), (object)null, "Add"));
        T("name null name", () => Delegate.CreateDelegate(typeof(IntFn), new C(3), (string)null));
        T("type static", () => Delegate.CreateDelegate(typeof(IntFn), c, "Twice"));
        T("type static case", () => Delegate.CreateDelegate(typeof(IntFn), c, "twice"));
        T("type static ignorecase", () => Delegate.CreateDelegate(typeof(IntFn), c, "TWICE", true));
        T("type static exact lower", () => Delegate.CreateDelegate(typeof(IntFn), c, "add"));
        T("type instance", () => Delegate.CreateDelegate(typeof(OpenInst), c, "Add"));
        T("type static inherited", () => Delegate.CreateDelegate(typeof(IntFn), typeof(D), "Twice"));
        T("type relaxed", () => Delegate.CreateDelegate(typeof(StrFn), c, "Echo"));
        T("type open generic", () => Delegate.CreateDelegate(typeof(IntFn), typeof(System.Collections.Generic.List<>), "Twice"));
        T("type missing nothrow", () => Delegate.CreateDelegate(typeof(IntFn), c, "Nope", false, false));
        T("type null", () => Delegate.CreateDelegate(typeof(IntFn), (Type)null, "Twice"));
        T("func generic", () => Delegate.CreateDelegate(typeof(Func<int, int>), twice));
        T("action closed", () => Delegate.CreateDelegate(typeof(Func<int>), new C(8), c.GetMethod("NoArgs")));
        Delegate a1 = Delegate.CreateDelegate(typeof(IntFn), twice), a2 = Delegate.CreateDelegate(typeof(IntFn), twice);
        Console.WriteLine(a1.Equals(a2) + " " + (a1.GetHashCode() == a2.GetHashCode()) + " " + ((IntFn)a1)(21) + " " + ((IntFn)Delegate.Combine(a1, a2))(1));
    }
}
