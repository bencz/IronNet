using System;
using System.Collections;
using System.Collections.Specialized;
using System.Linq;

// The non-generic collections against .NET: ArrayList (ranges, sorting, binary search, adapters, wrappers), Hashtable
// (comparers, providers, clone, enumeration), Queue, Stack, SortedList, BitArray, CollectionBase, DictionaryBase,
// ReadOnlyCollectionBase, the case-insensitive comparers and CollectionsUtil, with the messages of invalid calls.
class NonGenericCollectionsTest
{
    static string J(IEnumerable e)
    {
        var parts = new System.Collections.Generic.List<string>();
        foreach (object o in e)
        {
            parts.Add(o is DictionaryEntry d ? d.Key + "=" + d.Value : o == null ? "null" : o.ToString());
        }
        return "[" + string.Join(",", parts) + "]";
    }

    static void Try(string label, Func<object> f)
    {
        try
        {
            object r = f();
            Console.WriteLine(label + ": " + (r is IEnumerable e && !(r is string) ? J(e) : r == null ? "null" : r.ToString()));
        }
        catch (Exception e)
        {
            Console.WriteLine(label + ": " + e.GetType().Name + ": " + e.Message);
        }
    }

    class People : CollectionBase
    {
        public int Add(string name) => List.Add(name);
        public string this[int i] => (string)List[i];
        protected override void OnInsert(int index, object value)
        {
            Console.WriteLine("insert " + index + " " + value);
        }
        protected override void OnValidate(object value)
        {
            if (!(value is string))
            {
                throw new ArgumentException("strings only");
            }
        }
        protected override void OnRemoveComplete(int index, object value)
        {
            Console.WriteLine("removed " + index + " " + value);
        }
    }

    class Ages : DictionaryBase
    {
        public void Add(string key, int value) => Dictionary.Add(key, value);
        public int this[string key] => (int)Dictionary[key];
        protected override void OnSet(object key, object oldValue, object newValue)
        {
            Console.WriteLine("set " + key + " " + oldValue + "->" + newValue);
        }
        protected override void OnClear()
        {
            Console.WriteLine("clear " + Count);
        }
    }

    class Frozen : ReadOnlyCollectionBase
    {
        public Frozen(params object[] items)
        {
            InnerList.AddRange(items);
        }
    }

    static void Main()
    {
        Console.WriteLine("-- ArrayList");
        ArrayList list = new ArrayList { 5, 3, 9, 1 };
        Console.WriteLine(list.Capacity + " " + list.Add(7) + " " + list.Capacity + " " + list.Count + " " + J(list) + " " + list.IndexOf(9) + " " + list.LastIndexOf(9) + " " + list.Contains(4));
        list.Insert(1, "x");
        list.InsertRange(0, new[] { 0, 0 });
        list.RemoveAt(2);
        list.Remove("x");
        list.RemoveRange(0, 1);
        Console.WriteLine(J(list) + " " + J(list.GetRange(1, 2)));
        list.Sort();
        Console.WriteLine(J(list) + " " + list.BinarySearch(7) + " " + list.BinarySearch(4) + " " + J(list.ToArray()) + " " + list.ToArray(typeof(int)).GetType().Name);
        list.Reverse();
        list.SetRange(1, new[] { 10, 11 });
        Console.WriteLine(J(list));
        Try("readonly add", () => ArrayList.ReadOnly(list).Add(1));
        Try("fixed add", () => ArrayList.FixedSize(list).Add(1));
        Try("fixed set", () => { IList f = ArrayList.FixedSize(list); f[0] = 99; return J(list); });
        Try("adapter", () => { ArrayList a = ArrayList.Adapter(new System.Collections.Generic.List<string> { "b", "a" }); a.Sort(); return a; });
        Try("repeat", () => ArrayList.Repeat("r", 3));
        Try("sync", () => ArrayList.Synchronized(list).IsSynchronized);
        Try("bad index", () => list[10]);
        Try("bad range", () => list.GetRange(2, 10));
        Try("sort mixed", () => { ArrayList m = new ArrayList { 1, "a" }; m.Sort(); return m; });
        Try("modified", () => { foreach (object o in list) list.Add(1); return null; });
        Try("ToArray wrong type", () => new ArrayList { "a" }.ToArray(typeof(int)));
        ArrayList clone = (ArrayList)list.Clone();
        clone.Clear();
        clone.TrimToSize();
        Console.WriteLine(clone.Capacity + " " + list.Count);

        Console.WriteLine("-- Hashtable");
        Hashtable table = new Hashtable { ["one"] = 1, ["two"] = 2 };
        table.Add("three", 3);
        table["one"] = 11;
        Console.WriteLine(table.Count + " " + table["one"] + " " + (table["none"] == null) + " " + table.ContainsKey("two") + " " + table.ContainsValue(3) + " " + table.Contains("three"));
        Console.WriteLine(J(table.Keys.Cast<string>().OrderBy(k => k)) + " " + J(table.Values.Cast<int>().OrderBy(v => v)));
        Try("dup", () => { table.Add("two", 0); return null; });
        Try("null key", () => { table[null] = 1; return null; });
        Hashtable ci = new Hashtable(StringComparer.OrdinalIgnoreCase) { ["A"] = 1 };
        Console.WriteLine(ci["a"] + " " + ci.ContainsKey("A"));
        Hashtable ci2 = CollectionsUtil.CreateCaseInsensitiveHashtable();
        ci2["Key"] = "v";
        Console.WriteLine(ci2["KEY"] + " " + CollectionsUtil.CreateCaseInsensitiveSortedList().GetType().Name);
        Hashtable copy = (Hashtable)table.Clone();
        table.Remove("one");
        Console.WriteLine(copy.Count + " " + table.Count + " " + Hashtable.Synchronized(table).IsSynchronized);
        Try("modified", () => { foreach (DictionaryEntry e in table) table["zz"] = 1; return null; });
        Try("value change", () => { foreach (DictionaryEntry e in copy) copy[e.Key] = 0; return copy.Count; });
        object[] entries = new object[table.Count + 1];
        table.Keys.CopyTo(entries, 1);
        Console.WriteLine(entries[0] == null);
        Hashtable big = new Hashtable();
        for (int i = 0; i < 1000; i++)
        {
            big[i] = i * 2;
        }
        for (int i = 0; i < 1000; i += 2)
        {
            big.Remove(i);
        }
        int sum = 0;
        foreach (DictionaryEntry e in big)
        {
            sum += (int)e.Value;
        }
        Console.WriteLine(big.Count + " " + sum + " " + big[999]);

        Console.WriteLine("-- Queue and Stack");
        Queue q = new Queue(new[] { 1, 2 });
        q.Enqueue(3);
        Console.WriteLine(q.Dequeue() + " " + q.Peek() + " " + J(q) + " " + q.Contains(3) + " " + J(q.ToArray()) + " " + J((Queue)q.Clone()));
        Try("queue empty", () => new Queue().Dequeue());
        Try("growFactor", () => new Queue(2, 11f));
        Stack st = new Stack(new[] { "a", "b" });
        st.Push("c");
        Console.WriteLine(st.Pop() + " " + st.Peek() + " " + J(st) + " " + st.Contains("a") + " " + J(st.ToArray()) + " " + J(Stack.Synchronized(st)));
        Try("stack empty", () => new Stack().Pop());

        Console.WriteLine("-- SortedList");
        SortedList sl = new SortedList { { "b", 2 }, { "a", 1 }, { "c", 3 } };
        Console.WriteLine(J(sl) + " " + sl.GetKey(0) + " " + sl.GetByIndex(2) + " " + sl.IndexOfKey("b") + " " + sl.IndexOfValue(3) + " " + J(sl.GetKeyList()) + J(sl.GetValueList()));
        sl.SetByIndex(0, 10);
        sl.RemoveAt(1);
        Console.WriteLine(J(sl) + " " + sl.ContainsKey("c") + " " + sl["c"]);
        Try("sl dup", () => { sl.Add("c", 0); return null; });
        Try("sl mixed keys", () => { sl.Add(1, 0); return null; });
        Try("sl keylist add", () => { sl.GetKeyList().Add("z"); return null; });

        Console.WriteLine("-- BitArray");
        BitArray bits = new BitArray(new[] { true, false, true, true, false, false, false, true, true });
        BitArray other = new BitArray(9, true);
        Console.WriteLine(bits.Count + " " + bits[3] + " " + J(bits));
        Console.WriteLine(J(((BitArray)bits.Clone()).And(new BitArray(new[] { 0xFF00 }) { Length = 9 })) + " " + J(((BitArray)bits.Clone()).Or(new BitArray(9))) + " " + J(((BitArray)bits.Clone()).Xor(other)) + " " + J(((BitArray)bits.Clone()).Not()));
        int[] ints = new int[1];
        bits.CopyTo(ints, 0);
        byte[] bytes = new byte[2];
        bits.CopyTo(bytes, 0);
        bool[] bools = new bool[9];
        bits.CopyTo(bools, 0);
        Console.WriteLine(ints[0] + " " + bytes[0] + "," + bytes[1] + " " + J(bools));
        BitArray fromInts = new BitArray(new[] { -1, 5 });
        fromInts.Length = 35;
        Console.WriteLine(fromInts.Count + " " + J(fromInts.Cast<bool>().Skip(30)));
        fromInts.Length = 70;
        fromInts.CopyTo(ints = new int[3], 0);
        Console.WriteLine(ints[0] + " " + ints[1] + " " + ints[2]);
        Try("and length", () => bits.And(new BitArray(3)));
        Try("bit index", () => bits[9]);
        Try("copy type", () => { bits.CopyTo(new long[1], 0); return null; });
        Try("modified", () => { foreach (bool b in bits) bits[0] = false; return null; });
        bits.SetAll(true);
        Console.WriteLine(J(bits) + " " + new BitArray(new byte[] { 0x81 }).Get(7));

        Console.WriteLine("-- bases");
        People people = new People();
        people.Add("ann");
        people.Add("bob");
        people.RemoveAt(0);
        Console.WriteLine(people.Count + " " + people[0]);
        Try("validate", () => ((IList)people).Add(5));
        Ages ages = new Ages();
        ages.Add("x", 1);
        ((IDictionary)ages)["x"] = 2;
        Console.WriteLine(ages["x"] + " " + ages.Count);
        ages.Clear();
        Frozen frozen = new Frozen(1, "two");
        Console.WriteLine(frozen.Count + " " + J(frozen));
        Try("frozen add", () => { ((IList)frozen).Add(1); return null; });

        Console.WriteLine("-- comparers");
        CaseInsensitiveComparer cic = CaseInsensitiveComparer.DefaultInvariant;
        Console.WriteLine(cic.Compare("abc", "ABC") + " " + Math.Sign(cic.Compare("a", "B")) + " " + Math.Sign(Comparer.Default.Compare(2, 10)));
        Try("comparer mismatch", () => Comparer.Default.Compare(1, "a"));
        Try("not comparable", () => Comparer.Default.Compare(new object(), new object()));
    }
}
