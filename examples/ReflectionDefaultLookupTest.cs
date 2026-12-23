using System;
using System.Collections.Generic;
using System.Reflection;

// The member lookups of Type without BindingFlags against .NET: public instance and static members, with the static
// members of base classes only under FlattenHierarchy.
class ReflectionDefaultLookupTest
{
    class B
    {
        public static int StaticBaseField = 1;
        public int BaseField = 2;
        public static int StaticBaseProperty { get; set; }
        public int BaseProperty { get; set; }
        public static event Action StaticBaseEvent;
        public event Action BaseEvent;
        public static void StaticBase() { StaticBaseEvent?.Invoke(); }
        public void InstanceBase() { BaseEvent?.Invoke(); }
        protected static void ProtectedStaticBase() { }
    }

    class D : B
    {
        public static int StaticDerivedField = 3;
        public static void StaticDerived() { }
        public void InstanceDerived() { }
    }

    static string Names(MemberInfo[] members)
    {
        List<string> names = new List<string>();
        foreach (MemberInfo member in members)
        {
            names.Add(member.Name);
        }
        names.Sort(StringComparer.Ordinal);
        return string.Join(",", names);
    }

    static void Main()
    {
        Console.WriteLine(Names(typeof(D).GetMethods()));
        Console.WriteLine(Names(typeof(D).GetFields()));
        Console.WriteLine(Names(typeof(D).GetProperties()));
        Console.WriteLine(Names(typeof(D).GetEvents()));
        BindingFlags[] flags =
        {
            BindingFlags.Public | BindingFlags.Static,
            BindingFlags.Public | BindingFlags.Static | BindingFlags.FlattenHierarchy,
            BindingFlags.NonPublic | BindingFlags.Static | BindingFlags.FlattenHierarchy,
            BindingFlags.Public | BindingFlags.Instance | BindingFlags.DeclaredOnly,
        };
        foreach (BindingFlags flag in flags)
        {
            Console.WriteLine(flag + ": " + Names(typeof(D).GetMethods(flag)) + " | " + Names(typeof(D).GetFields(flag)));
        }
        Console.WriteLine((typeof(D).GetMethod("StaticBase") == null) + " " + (typeof(D).GetMethod("ReferenceEquals") == null) + " " +
                          (typeof(D).GetMethod("InstanceBase") != null) + " " + (typeof(D).GetMethod("StaticBase", Type.EmptyTypes) == null));
        Console.WriteLine((typeof(D).GetField("StaticBaseField") == null) + " " + (typeof(D).GetProperty("StaticBaseProperty") == null) + " " +
                          (typeof(D).GetEvent("StaticBaseEvent") == null) + " " + (typeof(D).GetEvent("BaseEvent") != null));
        Console.WriteLine((typeof(B).GetMethod("StaticBase") != null) + " " + (typeof(D).GetField("StaticDerivedField") != null));
    }
}
