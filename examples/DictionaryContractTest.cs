using System;
using System.Collections;
using System.Collections.Generic;
// Dictionary<TKey, TValue> against .NET: enumeration order after removals and reuse, the public enumerator structs of
// the dictionary and its key and value collections, the non-generic views, error messages, and which changes
// invalidate an enumeration.
class DictionaryContractTest {
  static void Main() {
    var d = new Dictionary<string, int>();
    for (int i = 0; i < 20; i++) d["k" + i] = i;
    d.Remove("k3"); d.Remove("k7"); d["x"] = 100; d["y"] = 101;
    foreach (KeyValuePair<string, int> kv in d) Console.Write(kv.Key + "=" + kv.Value + " ");
    Console.WriteLine();
    Dictionary<string, int>.Enumerator e = d.GetEnumerator();
    e.MoveNext(); Console.WriteLine(e.Current.Key);
    IDictionaryEnumerator de = ((IDictionary)d).GetEnumerator();
    try { Console.WriteLine(de.Key); } catch (Exception ex) { Console.WriteLine(ex.Message); }
    de.MoveNext(); Console.WriteLine(de.Entry.Key + " " + de.Value + " " + ((DictionaryEntry)de.Current).Value);
    foreach (string k in d.Keys) Console.Write(k); Console.WriteLine();
    foreach (int v in d.Values) Console.Write(v); Console.WriteLine();
    Dictionary<string, int>.KeyCollection.Enumerator ke = d.Keys.GetEnumerator(); ke.MoveNext(); Console.WriteLine(ke.Current);
    Console.WriteLine(d.TryAdd("x", 5) + " " + d.TryAdd("z", 5) + " " + d.Remove("z", out int removed) + " " + removed + " " + d.ContainsValue(101) + " " + d.Keys.Contains("y"));
    try { d.Add("x", 1); } catch (ArgumentException ex) { Console.WriteLine(ex.Message); }
    try { int v = d["nope"]; } catch (KeyNotFoundException ex) { Console.WriteLine(ex.Message); }
    try { d[null] = 1; } catch (ArgumentNullException ex) { Console.WriteLine(ex.Message); }
    try { foreach (var kv in d) d.Add("q" + kv.Value, 0); } catch (InvalidOperationException ex) { Console.WriteLine(ex.Message); }
    foreach (var kv in d) d[kv.Key] = kv.Value + 1;
    Console.WriteLine(d["x"] + " " + d.Count);
    var copy = new Dictionary<string, int>(d, StringComparer.OrdinalIgnoreCase);
    Console.WriteLine(copy["X"] + " " + copy.Comparer.Equals("A", "a") + " " + copy.Count);
    IDictionary nd = copy;
    try { nd.Add(1, 2); } catch (ArgumentException ex) { Console.WriteLine(ex.Message); }
    Console.WriteLine(nd["missing"] == null);
    var pairs = new KeyValuePair<string, int>[30]; ((ICollection<KeyValuePair<string, int>>)d).CopyTo(pairs, 1); Console.WriteLine(pairs[1].Key);
    object[] objs = new object[30]; ((ICollection)d.Values).CopyTo(objs, 0); Console.WriteLine(objs[0]);
    IReadOnlyDictionary<string, int> ro = d; Console.WriteLine(ro.ContainsKey("k0") + " " + ro["k1"]);
    d.Clear(); Console.WriteLine(d.Count + " " + d.ContainsKey("x"));
    var ints = new Dictionary<int, string> { { 3, "c" }, { 1, "a" } };
    ints.Remove(3); ints[2] = "b"; ints[3] = "c";
    foreach (var kv in ints) Console.Write(kv.Key); Console.WriteLine();
    Console.WriteLine(ints.EnsureCapacity(100) >= 100);
    ints.TrimExcess(); foreach (var kv in ints) Console.Write(kv.Value); Console.WriteLine();
  }
}
