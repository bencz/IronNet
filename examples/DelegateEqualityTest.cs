using System;
// Delegate combination, removal and equality against .NET: invocation lists compare element by element, removal
// takes the last contiguous occurrence, GetInvocationList returns a copy, and mixed delegate types are rejected.
class DelegateEqualityTest {
  static void A() { Console.Write("a"); }
  static void B() { Console.Write("b"); }
  int n; void Inst() { Console.Write("i" + n); }
  static void Main() {
    Action a = A, b = B;
    Action ab = a + b;
    Console.WriteLine((ab == a) + " " + (ab - ab == null) + " " + ((a + b + a + b) - (a + b)).GetInvocationList().Length + " " + ((a - (a + b)) == a));
    ab(); Console.WriteLine();
    Action abab = a + b + a + b; (abab - (a + b))(); Console.WriteLine();
    ((a + b + a) - a)(); Console.WriteLine();
    Delegate[] list = ab.GetInvocationList(); list[0] = null; ab(); Console.WriteLine();
    Console.WriteLine((a + b).Equals(a + b) + " " + (a == new Action(A)) + " " + ((Delegate)null == (Delegate)null) + " " + (Delegate.Combine(null, null) == null) + " " + (Delegate.Remove(a, null) == (Delegate)a));
    DelegateEqualityTest p = new DelegateEqualityTest(); p.n = 3; Action i1 = p.Inst, i2 = p.Inst; Console.WriteLine((i1 == i2) + " " + (i1.Target == p) + " " + ((Action)new DelegateEqualityTest().Inst == (Action)p.Inst));
    Console.WriteLine(a.Method.Name + " " + ab.Method.Name + " " + (a.Target == null));
    try { Delegate.Combine(a, new Func<int>(() => 1)); } catch (Exception e) { Console.WriteLine(e.GetType() + ": " + e.Message); }
    try { Delegate.Remove(a, new Func<int>(() => 1)); } catch (Exception e) { Console.WriteLine(e.GetType() + ": " + e.Message); }
    Action all = a + b + a; Console.WriteLine(Delegate.RemoveAll(all, a).GetInvocationList().Length);
    Action c = (Action)ab.Clone(); c(); Console.WriteLine(" " + (c == ab));
    EventHandler h = null; h += (s, e) => Console.Write("h1"); h += (s, e) => Console.Write("h2"); h(null, EventArgs.Empty); Console.WriteLine();
  }
}
