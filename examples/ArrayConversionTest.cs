using System;
using System.Collections.Generic;

// Array element conversions against .NET: SetValue's primitive widening, enum and nullable handling and its
// InvalidCastException and ArgumentException; Array.Copy's raw, boxing, unboxing, widening and downcasting copies and
// its ArrayTypeMismatchException, InvalidCastException and RankException; ConstrainedCopy; and an array used through
// IList<T> (indexer bounds, IndexOf, CopyTo, the fixed-size and read-only errors, covariant stores).
enum Color
{
    Red,
    Green,
}

class ArrayConversionTest
{
    static void T(string l, Func<string> f)
    {
        try
        {
            Console.WriteLine(l + ": " + f());
        }
        catch (Exception e)
        {
            Console.WriteLine(l + ": " + e.GetType().Name + ": " + e.Message);
        }
    }

    static void T(string l, Action a)
    {
        T(l, () =>
        {
            a();
            return "ok";
        });
    }

    static string J(Array a)
    {
        List<string> p = new List<string>();
        foreach (object o in a)
        {
            p.Add(o == null ? "null" : o + ":" + o.GetType().Name);
        }
        return string.Join(",", p);
    }

    static void Main()
    {
        T("set int<-string", () => { var a = new int[1]; a.SetValue("x", 0); return J(a); });
        T("set long<-int", () => { var a = new long[1]; a.SetValue(5, 0); return J(a); });
        T("set double<-int", () => { var a = new double[1]; a.SetValue(5, 0); return J(a); });
        T("set int<-long", () => { var a = new int[1]; a.SetValue(5L, 0); return J(a); });
        T("set float<-ulong", () => { var a = new float[1]; a.SetValue(5UL, 0); return J(a); });
        T("set char<-byte", () => { var a = new char[1]; a.SetValue((byte)65, 0); return J(a); });
        T("set int<-char", () => { var a = new int[1]; a.SetValue('A', 0); return J(a); });
        T("set ushort<-char", () => { var a = new ushort[1]; a.SetValue('A', 0); return J(a); });
        T("set short<-sbyte", () => { var a = new short[1]; a.SetValue((sbyte)-3, 0); return J(a); });
        T("set int<-bool", () => { var a = new int[1]; a.SetValue(true, 0); return J(a); });
        T("set int<-null", () => { var a = new int[] { 7 }; a.SetValue(null, 0); return J(a); });
        T("set int?<-int", () => { var a = new int?[1]; a.SetValue(3, 0); return J(a); });
        T("set int?<-long", () => { var a = new int?[1]; a.SetValue(3L, 0); return J(a); });
        T("set string<-int", () => { var a = new string[1]; a.SetValue(3, 0); return J(a); });
        T("set object<-int", () => { var a = new object[1]; a.SetValue(3, 0); return J(a); });
        T("set enum<-int", () => { var a = new Color[1]; a.SetValue(1, 0); return J(a); });
        T("set int<-enum", () => { var a = new int[1]; a.SetValue(Color.Green, 0); return J(a); });
        T("set long<-enum", () => { var a = new long[1]; a.SetValue(Color.Green, 0); return J(a); });
        T("set covariant", () => { object[] a = new string[1]; a.SetValue(1, 0); return J(a); });
        T("copy int->long", () => { var d = new long[2]; Array.Copy(new int[] { 1, 2 }, d, 2); return J(d); });
        T("copy int->double", () => { var d = new double[2]; Array.Copy(new int[] { 1, 2 }, d, 2); return J(d); });
        T("copy long->int", () => { var d = new int[2]; Array.Copy(new long[] { 1, 2 }, d, 2); return J(d); });
        T("copy int->uint", () => { var d = new uint[2]; Array.Copy(new int[] { -1, 2 }, d, 2); return J(d); });
        T("copy int->object", () => { var d = new object[2]; Array.Copy(new int[] { 1, 2 }, d, 2); return J(d); });
        T("copy int->IComparable", () => { var d = new IComparable[2]; Array.Copy(new int[] { 1, 2 }, d, 2); return J(d); });
        T("copy int->ValueType", () => { var d = new ValueType[2]; Array.Copy(new int[] { 1, 2 }, d, 2); return J(d); });
        T("copy int->string", () => { var d = new string[2]; Array.Copy(new int[] { 1, 2 }, d, 2); return J(d); });
        T("copy object->int", () => { var d = new int[2]; Array.Copy(new object[] { 1, 2 }, d, 2); return J(d); });
        T("copy object->int bad", () => { var d = new int[2]; Array.Copy(new object[] { 1, "x" }, d, 2); return J(d); });
        T("copy object->int null", () => { var d = new int[2]; Array.Copy(new object[] { 1, null }, d, 2); return J(d); });
        T("copy object->int long", () => { var d = new int[2]; Array.Copy(new object[] { 1, 2L }, d, 2); return J(d); });
        T("copy object->string", () => { var d = new string[2]; Array.Copy(new object[] { "a", null }, d, 2); return J(d); });
        T("copy object->string bad", () => { var d = new string[3]; Array.Copy(new object[] { "a", 1, "c" }, d, 3); return J(d); });
        T("copy string->object", () => { var d = new object[2]; Array.Copy(new string[] { "a", "b" }, d, 2); return J(d); });
        T("copy string->int", () => { var d = new int[2]; Array.Copy(new string[] { "a", "b" }, d, 2); return J(d); });
        T("copy enum->int", () => { var d = new int[2]; Array.Copy(new Color[] { Color.Green, Color.Red }, d, 2); return J(d); });
        T("copy int->enum", () => { var d = new Color[2]; Array.Copy(new int[] { 1, 0 }, d, 2); return J(d); });
        T("copy int->int?", () => { var d = new int?[2]; Array.Copy(new int[] { 1, 0 }, d, 2); return J(d); });
        T("copy int?->int", () => { var d = new int[2]; Array.Copy(new int?[] { 1, null }, d, 2); return J(d); });
        T("copy rank", () => { Array.Copy(new int[2], new int[2, 2], 2); return ""; });
        T("copy IComparable->int", () => { var d = new int[1]; Array.Copy(new IComparable[] { 5 }, d, 1); return J(d); });
        T("copy self overlap", () => { var a = new[] { 1, 2, 3, 4 }; Array.Copy(a, 0, a, 1, 3); return J(a); });
        T("constrained int->long", () => { Array.ConstrainedCopy(new int[1], 0, new long[1], 0, 1); return ""; });
        T("constrained string->object", () => { var d = new object[1]; Array.ConstrainedCopy(new string[] { "s" }, 0, d, 0, 1); return J(d); });
        T("constrained object->string", () => { Array.ConstrainedCopy(new object[1], 0, new string[1], 0, 1); return ""; });

        IList<int> il = new int[] { 1, 2, 3 };
        Console.WriteLine(il[1] + " " + il.IndexOf(3) + " " + il.Contains(5) + " " + il.Count + " " + il.IsReadOnly);
        il[0] = 9; Console.WriteLine(il[0]);
        T("get", () => { var x = il[3]; });
        T("set", () => il[-1] = 0);
        T("add", () => il.Add(1));
        T("insert", () => il.Insert(0, 1));
        T("remove", () => il.Remove(1));
        T("removeat", () => il.RemoveAt(0));
        T("clear", () => il.Clear());
        int[] dest = new int[4];
        il.CopyTo(dest, 1); Console.WriteLine(string.Join(",", dest));
        T("copyto short", () => il.CopyTo(new int[2], 0));
        T("copyto null", () => il.CopyTo(null, 0));
        T("copyto neg", () => il.CopyTo(dest, -1));
        IList<string> ls = new string[] { "a", null, "c" };
        Console.WriteLine(ls.IndexOf(null) + " " + ls.Contains("c"));
        object[] cov = new string[] { "x" };
        T("covariant store", () => cov[0] = 1);
    }
}
