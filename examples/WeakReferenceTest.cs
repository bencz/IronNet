using System;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;

// WeakReference, WeakReference<T> and weak GCHandles: targets stay while referenced and are cleared once collected
// (with and without resurrection tracking), retargeting, a derived WeakReference, and GC.GetGeneration of a weak
// reference.
class Node { public int V; public Node(int v) { V = v; } }
class Phoenix
{
    public static Phoenix Saved;
    public int V = 7;
    ~Phoenix() { Saved = this; }
}
class Derived : WeakReference
{
    public Derived(object o) : base(o) { }
    public override bool IsAlive => true;
}
class WeakReferenceTest
{
    static void T(string name, Func<object> f)
    {
        try { object r = f(); Console.WriteLine(name + ": " + (r ?? "null")); }
        catch (Exception e) { Console.WriteLine(name + ": " + e.GetType().FullName + ": " + e.Message); }
    }
    [MethodImpl(MethodImplOptions.NoInlining)]
    static WeakReference MakeWeak(bool track) => new WeakReference(new Node(1), track);
    [MethodImpl(MethodImplOptions.NoInlining)]
    static WeakReference<Node> MakeWeakT() => new WeakReference<Node>(new Node(2));
    [MethodImpl(MethodImplOptions.NoInlining)]
    static GCHandle MakeHandle(GCHandleType type) => GCHandle.Alloc(new Node(3), type);
    [MethodImpl(MethodImplOptions.NoInlining)]
    static void MakePhoenix(out WeakReference shortWeak, out WeakReference longWeak)
    {
        Phoenix p = new Phoenix();
        shortWeak = new WeakReference(p, false);
        longWeak = new WeakReference(p, true);
    }
    static void Collect() { GC.Collect(); GC.WaitForPendingFinalizers(); GC.Collect(); }
    static void Main()
    {
        Node keep = new Node(10);
        WeakReference w = new WeakReference(keep);
        T("alive", () => w.IsAlive + " " + ((Node)w.Target).V + " " + w.TrackResurrection);
        WeakReference wt = new WeakReference(keep, true);
        T("track", () => wt.TrackResurrection);
        Collect();
        T("alive after GC", () => w.IsAlive + " " + ((Node)w.Target).V);
        WeakReference dead = MakeWeak(false);
        WeakReference deadTrack = MakeWeak(true);
        Collect();
        T("dead", () => dead.IsAlive + " " + (dead.Target == null));
        T("dead track", () => deadTrack.IsAlive + " " + (deadTrack.Target == null) + " " + deadTrack.TrackResurrection);
        T("generation dead", () => GC.GetGeneration(dead));
        T("generation alive", () => GC.GetGeneration(w) >= 0);
        T("generation null", () => GC.GetGeneration((WeakReference)null));
        T("generation obj null", () => GC.GetGeneration((object)null));
        dead.Target = keep;
        T("retarget", () => dead.IsAlive + " " + ((Node)dead.Target).V);
        dead.Target = null;
        T("set null", () => dead.IsAlive + " " + (dead.Target == null));
        T("null target ctor", () => { var n = new WeakReference(null); return n.IsAlive + " " + (n.Target == null); });
        T("derived", () => new Derived(null).IsAlive);
        WeakReference<Node> g = new WeakReference<Node>(keep);
        T("generic", () => { Node n; bool ok = g.TryGetTarget(out n); return ok + " " + n.V; });
        WeakReference<Node> gd = MakeWeakT();
        Collect();
        T("generic dead", () => { Node n; bool ok = gd.TryGetTarget(out n); return ok + " " + (n == null); });
        gd.SetTarget(keep);
        T("generic set", () => { Node n; bool ok = gd.TryGetTarget(out n); return ok + " " + n.V; });
        gd.SetTarget(null);
        T("generic set null", () => { Node n; return gd.TryGetTarget(out n); });
        GCHandle hw = MakeHandle(GCHandleType.Weak);
        GCHandle hn = MakeHandle(GCHandleType.Normal);
        Collect();
        T("handle weak dead", () => hw.Target == null);
        T("handle normal alive", () => ((Node)hn.Target).V);
        hw.Free();
        hn.Free();
        T("handle weak freed", () => hw.IsAllocated);
        WeakReference shortWeak, longWeak;
        MakePhoenix(out shortWeak, out longWeak);
        Collect();
        T("resurrected short", () => shortWeak.IsAlive);
        T("resurrected long", () => longWeak.IsAlive + " " + ((Phoenix)longWeak.Target).V + " " + ReferenceEquals(longWeak.Target, Phoenix.Saved));
        GC.KeepAlive(keep);
    }
}
