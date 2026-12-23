using System;
using System.Collections;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using System.Collections.Specialized;
using System.ComponentModel;

// System.Collections.ObjectModel against .NET: Collection<T> and its protected hooks, ReadOnlyCollection<T>,
// ReadOnlyDictionary<TKey,TValue>, KeyedCollection<TKey,TItem> (dictionary threshold, ChangeItemKey),
// ObservableCollection<T> and ReadOnlyObservableCollection<T> events (CollectionChanged and PropertyChanged, Move,
// reentrancy), and NotifyCollectionChangedEventArgs validation.
class ObjectModelTest
{
    class Logged : Collection<int>
    {
        protected override void InsertItem(int index, int item)
        {
            Console.WriteLine("insert " + index + " " + item);
            base.InsertItem(index, item);
        }

        protected override void SetItem(int index, int item)
        {
            Console.WriteLine("set " + index + " " + item);
            base.SetItem(index, item);
        }

        protected override void RemoveItem(int index)
        {
            Console.WriteLine("remove " + index);
            base.RemoveItem(index);
        }

        protected override void ClearItems()
        {
            Console.WriteLine("clear");
            base.ClearItems();
        }
    }

    class Person
    {
        public string Name;
        public int Age;
        public override string ToString() => Name + ":" + Age;
    }

    class PeopleByName : KeyedCollection<string, Person>
    {
        public PeopleByName() : base(StringComparer.OrdinalIgnoreCase, 2)
        {
        }

        protected override string GetKeyForItem(Person item) => item.Name;

        public bool HasDictionary => Dictionary != null;

        public void Rename(Person p, string name)
        {
            ChangeItemKey(p, name);
            p.Name = name;
        }
    }

    static string S<T>(IEnumerable<T> e) => "[" + string.Join(",", e) + "]";

    static void Try(string label, Action a)
    {
        try
        {
            a();
            Console.WriteLine(label + ": ok");
        }
        catch (Exception e)
        {
            Console.WriteLine(label + ": " + e.GetType().Name + ": " + e.Message);
        }
    }

    static string Describe(NotifyCollectionChangedEventArgs e)
    {
        return e.Action + " new=" + (e.NewItems == null ? "null" : S(Cast(e.NewItems))) + "@" + e.NewStartingIndex + " old=" + (e.OldItems == null ? "null" : S(Cast(e.OldItems))) + "@" + e.OldStartingIndex;
    }

    static IEnumerable<object> Cast(IList list)
    {
        foreach (object o in list)
        {
            yield return o;
        }
    }

    static void Main()
    {
        Console.WriteLine("-- Collection");
        Logged logged = new Logged { 1, 2 };
        logged[0] = 5;
        logged.Insert(1, 9);
        logged.Remove(2);
        Console.WriteLine(S(logged) + " " + logged.Count + " " + logged.IndexOf(9) + " " + logged.Contains(5));
        logged.Clear();
        Collection<string> wrapped = new Collection<string>(new List<string> { "a" });
        wrapped.Add("b");
        Console.WriteLine(S(wrapped));
        Try("wrap array add", () => new Collection<int>(new int[2]).Add(1));
        Try("index", () => { var x = logged[3]; });
        Try("IList wrong type", () => ((IList)wrapped).Add(1));

        Console.WriteLine("-- ReadOnlyCollection");
        List<int> backing = new List<int> { 3, 4 };
        ReadOnlyCollection<int> ro = backing.AsReadOnly();
        backing.Add(5);
        Console.WriteLine(S(ro) + " " + ro.Count + " " + ro[2] + " " + ro.Contains(4) + " " + ro.IndexOf(5));
        Try("ro add", () => ((ICollection<int>)ro).Add(1));
        Try("ro set", () => ((IList<int>)ro)[0] = 1);
        Try("ro null", () => new ReadOnlyCollection<int>(null));

        Console.WriteLine("-- ReadOnlyDictionary");
        Dictionary<string, int> dict = new Dictionary<string, int> { ["a"] = 1 };
        ReadOnlyDictionary<string, int> rod = new ReadOnlyDictionary<string, int>(dict);
        dict["b"] = 2;
        Console.WriteLine(rod.Count + " " + rod["b"] + " " + rod.ContainsKey("a") + " " + rod.TryGetValue("z", out int z) + z + " " + S(rod.Keys) + S(rod.Values));
        Try("rod add", () => ((IDictionary<string, int>)rod).Add("c", 3));
        Try("rod keys add", () => ((ICollection<string>)rod.Keys).Add("c"));
        Try("rod missing", () => { var x = rod["zz"]; });
        Console.WriteLine(((IDictionary)rod).IsReadOnly + " " + ((IDictionary)rod)["a"]);

        Console.WriteLine("-- KeyedCollection");
        PeopleByName people = new PeopleByName();
        Person ann = new Person { Name = "Ann", Age = 30 };
        people.Add(ann);
        people.Add(new Person { Name = "Bob", Age = 40 });
        Console.WriteLine(people.Count + " " + people["ann"] + " " + people.Contains("BOB") + " " + !people.HasDictionary);
        people.Add(new Person { Name = "Cid", Age = 50 });
        Console.WriteLine(!people.HasDictionary + " " + people["cid"] + " " + people[0]);
        people.Rename(ann, "Anna");
        Console.WriteLine(people.Contains("ann") + " " + people["anna"] + " " + people.Remove("bob") + " " + S(people));
        Try("dup key", () => people.Add(new Person { Name = "CID" }));
        Try("missing key", () => { var x = people["nobody"]; });
        Try("null key", () => { var x = people[(string)null]; });

        Console.WriteLine("-- ObservableCollection");
        ObservableCollection<string> oc = new ObservableCollection<string> { "a", "b" };
        oc.CollectionChanged += (s, e) => Console.WriteLine("changed " + Describe(e));
        ((INotifyPropertyChanged)oc).PropertyChanged += (s, e) => Console.WriteLine("property " + e.PropertyName);
        oc.Add("c");
        oc.Insert(0, "z");
        oc[1] = "A";
        oc.Move(0, 3);
        oc.RemoveAt(1);
        oc.Remove("nope");
        Console.WriteLine(S(oc));
        oc.Clear();
        ReadOnlyObservableCollection<string> rooc = new ReadOnlyObservableCollection<string>(oc);
        ((INotifyCollectionChanged)rooc).CollectionChanged += (s, e) => Console.WriteLine("ro changed " + e.Action);
        oc.Add("x");
        Console.WriteLine(S(rooc) + " " + rooc.Count);
        ObservableCollection<int> reentrant = new ObservableCollection<int>();
        reentrant.CollectionChanged += (s, e) => { if (reentrant.Count < 3) reentrant.Add(reentrant.Count); };
        reentrant.Add(0);
        Console.WriteLine(S(reentrant));
        reentrant.CollectionChanged += (s, e) => { };
        Try("reentrancy", () => reentrant.Add(9));
        Console.WriteLine(S(new ObservableCollection<int>(new[] { 3, 1 })));

        Console.WriteLine("-- event args");
        Console.WriteLine(Describe(new NotifyCollectionChangedEventArgs(NotifyCollectionChangedAction.Reset)));
        Console.WriteLine(Describe(new NotifyCollectionChangedEventArgs(NotifyCollectionChangedAction.Add, "x", 2)));
        Console.WriteLine(Describe(new NotifyCollectionChangedEventArgs(NotifyCollectionChangedAction.Replace, "n", "o", 1)));
        Console.WriteLine(Describe(new NotifyCollectionChangedEventArgs(NotifyCollectionChangedAction.Move, new List<string> { "m" }, 4, 1)));
        Console.WriteLine(Describe(new NotifyCollectionChangedEventArgs(NotifyCollectionChangedAction.Remove, new List<int> { 1, 2 }, 0)));
        Try("reset with item", () => new NotifyCollectionChangedEventArgs(NotifyCollectionChangedAction.Reset, "x"));
        Try("add without item list", () => new NotifyCollectionChangedEventArgs(NotifyCollectionChangedAction.Add, (IList)null));
        Try("move negative", () => new NotifyCollectionChangedEventArgs(NotifyCollectionChangedAction.Move, "m", -1, 0));
        Console.WriteLine(new PropertyChangedEventArgs("P").PropertyName + " " + new PropertyChangingEventArgs(null).PropertyName);
    }
}
