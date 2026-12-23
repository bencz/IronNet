using System; using System.Threading.Tasks;
// The argument checks of Task.WhenAll, WhenAny, WaitAll and WaitAny against .NET, each with its own message.
class TaskArgumentsTest { static void T(string l, Action a) { try { a(); Console.WriteLine(l + " ok"); } catch (Exception e) { Console.WriteLine(l + " " + e.GetType().Name + ": " + e.Message); } }
static void Main() {
    T("WhenAll empty", () => Task.WhenAll(new Task[0]).Wait());
    T("WhenAll null", () => Task.WhenAll(new Task[] { null }));
    T("WhenAny empty", () => Task.WhenAny(new Task[0]));
    T("WhenAny null", () => Task.WhenAny(new Task[] { null }));
    T("WhenAllT null", () => Task.WhenAll(new Task<int>[] { null }));
    T("WhenAnyT empty", () => Task.WhenAny(new Task<int>[0]));
    T("WaitAll null", () => Task.WaitAll(new Task[] { null }));
    T("WaitAny null", () => Task.WaitAny(new Task[] { null }));
    T("WaitAny empty", () => Console.WriteLine(Task.WaitAny(new Task[0])));
    T("WaitAll arr null", () => Task.WaitAll((Task[])null));
}}
