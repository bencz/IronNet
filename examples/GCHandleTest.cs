using System;
using System.Runtime.InteropServices;

// GCHandle: allocation of each handle type, the pinning rule (no references in the object), AddrOfPinnedObject for
// arrays, strings, classes and boxed values, the errors of uninitialized and freed handles, and a stale copy of a freed
// handle after the runtime reused its slot.
class C { public int A; }
class R { public object O = new object(); }
struct S { public int X; public string Y; public S(int x, string y) { X = x; Y = y; } }
class GCHandleTest
{
    static void T(string name, Func<object> f)
    {
        try { object r = f(); Console.WriteLine(name + ": " + (r ?? "null")); }
        catch (Exception e) { Console.WriteLine(name + ": " + e.GetType().FullName + ": " + e.Message + (e is ArgumentException ae ? " [" + ae.ParamName + "]" : "")); }
    }
    static void Main()
    {
        T("pin null", () => { var h = GCHandle.Alloc(null, GCHandleType.Pinned); var a = h.AddrOfPinnedObject(); h.Free(); return a == IntPtr.Zero; });
        T("pin object", () => { var h = GCHandle.Alloc(new object(), GCHandleType.Pinned); h.Free(); return "ok"; });
        T("pin C", () => { var h = GCHandle.Alloc(new C(), GCHandleType.Pinned); h.Free(); return "ok"; });
        T("pin R", () => { var h = GCHandle.Alloc(new R(), GCHandleType.Pinned); h.Free(); return "ok"; });
        T("pin string", () => { var h = GCHandle.Alloc("abc", GCHandleType.Pinned); h.Free(); return "ok"; });
        T("pin int[]", () => { var h = GCHandle.Alloc(new int[3], GCHandleType.Pinned); h.Free(); return "ok"; });
        T("pin object[]", () => { var h = GCHandle.Alloc(new object[3], GCHandleType.Pinned); h.Free(); return "ok"; });
        T("pin string[]", () => { var h = GCHandle.Alloc(new string[3], GCHandleType.Pinned); h.Free(); return "ok"; });
        T("pin S[]", () => { var h = GCHandle.Alloc(new S[] { new S(1, "a") }, GCHandleType.Pinned); h.Free(); return "ok"; });
        T("pin boxed int", () => { var h = GCHandle.Alloc(5, GCHandleType.Pinned); h.Free(); return "ok"; });
        T("pin boxed S", () => { var h = GCHandle.Alloc(new S(2, "b"), GCHandleType.Pinned); h.Free(); return "ok"; });
        T("pin int[,]", () => { var h = GCHandle.Alloc(new int[2,2], GCHandleType.Pinned); h.Free(); return "ok"; });
        T("pin typeof", () => { var h = GCHandle.Alloc(typeof(C), GCHandleType.Pinned); h.Free(); return "ok"; });
        T("pin typeof int", () => { var h = GCHandle.Alloc(typeof(int), GCHandleType.Pinned); h.Free(); return "ok"; });
        T("pin delegate", () => { Func<int> f = () => 1; var h = GCHandle.Alloc(f, GCHandleType.Pinned); h.Free(); return "ok"; });
        T("pin exception", () => { var h = GCHandle.Alloc(new Exception(), GCHandleType.Pinned); h.Free(); return "ok"; });
        T("pin enum", () => { var h = GCHandle.Alloc(DayOfWeek.Monday, GCHandleType.Pinned); h.Free(); return "ok"; });
        T("pin nullable boxed", () => { int? n = 3; var h = GCHandle.Alloc(n, GCHandleType.Pinned); h.Free(); return "ok"; });
        T("type 4", () => { var h = GCHandle.Alloc(1, (GCHandleType)4); return "ok"; });
        T("type -1", () => { var h = GCHandle.Alloc(1, (GCHandleType)(-1)); return "ok"; });
        T("default Target", () => default(GCHandle).Target);
        T("default set Target", () => { var h = default(GCHandle); h.Target = 1; return "ok"; });
        T("default Free", () => { var h = default(GCHandle); h.Free(); return "ok"; });
        T("default Addr", () => default(GCHandle).AddrOfPinnedObject());
        T("default IsAllocated", () => default(GCHandle).IsAllocated);
        T("FromIntPtr 0", () => GCHandle.FromIntPtr(IntPtr.Zero));
        T("explicit 0", () => (GCHandle)IntPtr.Zero);
        T("ToIntPtr default", () => GCHandle.ToIntPtr(default(GCHandle)) == IntPtr.Zero);
        T("explicit default", () => (IntPtr)default(GCHandle) == IntPtr.Zero);
        T("free twice same", () => { var h = GCHandle.Alloc(1); h.Free(); h.Free(); return "ok"; });
        T("free then IsAllocated", () => { var h = GCHandle.Alloc(1); h.Free(); return h.IsAllocated; });
        T("Addr normal", () => { var h = GCHandle.Alloc(new int[1]); try { return h.AddrOfPinnedObject(); } finally { h.Free(); } });
        T("Addr weak", () => { var h = GCHandle.Alloc(new int[1], GCHandleType.Weak); try { return h.AddrOfPinnedObject(); } finally { h.Free(); } });
        T("set pinned non-pinnable", () => { var h = GCHandle.Alloc(new int[1], GCHandleType.Pinned); try { h.Target = new R(); return "ok"; } finally { h.Free(); } });
        T("set pinned null", () => { var h = GCHandle.Alloc(new int[1], GCHandleType.Pinned); try { h.Target = null; return h.AddrOfPinnedObject() == IntPtr.Zero; } finally { h.Free(); } });
        T("set normal R", () => { var h = GCHandle.Alloc(null); try { h.Target = new R(); return h.Target.GetType().Name; } finally { h.Free(); } });
        T("equality", () =>
        {
            var h = GCHandle.Alloc(1);
            var g = GCHandle.FromIntPtr(GCHandle.ToIntPtr(h));
            bool r = h == g && h.Equals(g) && h.Equals((object)g) && !(h != g) && h.GetHashCode() == g.GetHashCode() && !h.Equals(null) && !h.Equals(1);
            h.Free();
            return r;
        });
        T("default eq", () => default(GCHandle) == new GCHandle() && default(GCHandle).GetHashCode() == 0);
        T("normal target", () => { var h = GCHandle.Alloc("x"); var t = h.Target; h.Free(); return t; });
        T("weak alive target", () => { object o = "y"; var h = GCHandle.Alloc(o, GCHandleType.WeakTrackResurrection); var t = h.Target; h.Free(); return t; });
        T("addr int[] data", () => { int[] a = { 7, 8 }; var h = GCHandle.Alloc(a, GCHandleType.Pinned); unsafe { int v = *(int*)h.AddrOfPinnedObject(); h.Free(); return v; } });
        T("addr int[] empty", () => { int[] a = new int[0]; var h = GCHandle.Alloc(a, GCHandleType.Pinned); bool nz = h.AddrOfPinnedObject() != IntPtr.Zero; h.Free(); return nz; });
        T("addr string data", () => { var h = GCHandle.Alloc("hi", GCHandleType.Pinned); unsafe { char v = *(char*)h.AddrOfPinnedObject(); h.Free(); return v; } });
        T("addr C field", () => { var c = new C { A = 42 }; var h = GCHandle.Alloc(c, GCHandleType.Pinned); unsafe { int v = *(int*)h.AddrOfPinnedObject(); h.Free(); return v; } });
        T("addr boxed int", () => { object b = 99; var h = GCHandle.Alloc(b, GCHandleType.Pinned); unsafe { int v = *(int*)h.AddrOfPinnedObject(); h.Free(); return v; } });
        T("addr int[,]", () => { var a = new int[2,2]; a[0,0] = 5; a[0,1] = 6; var h = GCHandle.Alloc(a, GCHandleType.Pinned); unsafe { int v = ((int*)h.AddrOfPinnedObject())[1]; h.Free(); return v; } });
        T("pinned then set pinnable", () => { var h = GCHandle.Alloc(null, GCHandleType.Pinned); h.Target = "zz"; unsafe { char v = *(char*)h.AddrOfPinnedObject(); h.Free(); return v; } });
        // A copy of a freed handle, used after the runtime had the chance to reuse the slot (string literals, locks and
        // exceptions root objects in handles): its target is never another owner's object, and freeing it again does
        // not free another owner's handle. .NET returns null for the target and ignores the second free; IronNet throws
        // InvalidOperationException for both.
        object owner = new object();
        GCHandle original = GCHandle.Alloc(owner);
        GCHandle stale = original;
        original.Free();
        for (int i = 0; i < 20; i++)
        {
            lock (owner)
            {
                try { throw new InvalidOperationException("slot reuse " + i); } catch (InvalidOperationException) { }
            }
            Console.Write("");
        }
        T("stale Target", () => { try { return stale.Target == null; } catch (InvalidOperationException) { return true; } });
        T("stale Free", () => { try { stale.Free(); } catch (InvalidOperationException) { } return "done"; });
        T("stale IsAllocated", () => stale.IsAllocated);
        GCHandle fresh = GCHandle.Alloc("fresh");
        T("fresh after stale", () => fresh.Target);
        fresh.Free();
        lock (owner)
        {
            T("literal after stale", () => "literal after stale".Length);
        }
    }
}
