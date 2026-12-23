# IronNet review: managed-corlib

Scope: all of `corlib/**/*.cs`, `corlib/corlib.csproj`, `tools/ApiAudit`, `tools/ConformanceHost` and
`docs/API-INVENTORY.md`. Method: code reading plus differential probes. Each probe is compiled (a) against IronNet's
corlib and run on IronNet, (b) for real .NET (10) and (c) against the official `netstandard.dll` 2.0.3 reference and run
on IronNet; outputs are compared. Findings that have been fixed are removed from this report; their regression tests
are the examples named in section 2. Paths are relative to the repository root.

## 1. Summary

- The corlib covers 385 of the 2417 types of the .NET Standard 2.0 contract (see `docs/API-INVENTORY.md`). Folders
  follow namespaces and each public type has its own file (arity families such as `Func`, `Action` and `ValueTuple`
  share one). Most of it is ported from dotnet/runtime `v10.0.0` and listed in `THIRD-PARTY-NOTICES.md`: the exception
  family, `String` and its comparison, search and manipulation members, `Char` and the Unicode tables, number
  formatting and parsing for every primitive, `Decimal` (with `DecCalc`), `Convert`, `BitConverter`, `IConvertible`,
  `Enum`, `Tuple`, `Lazy<T>`, `Random`, `Guid`, composite formatting, `StringBuilder`, the encodings,
  `DateTime`, `DateTimeOffset` and `TimeSpan` formatting (`DateTimeFormat`, `TimeSpanFormat`), `Debug`,
  the invariant-mode globalization types, `TextWriter`/`TextReader`, `Console`, all of `System.Linq.Enumerable`, the
  generic collections (`List`, `Dictionary`, `HashSet`, `Queue`, `Stack`, `LinkedList`,
  `SortedSet`, `SortedDictionary`, `SortedList`), the non-generic ones (`ArrayList`, `Hashtable`, `Queue`, `Stack`,
  `SortedList`, `BitArray`, the `*Base` classes, the comparers), `System.Collections.ObjectModel` (including
  `ObservableCollection` and `KeyedCollection`), `ValueTuple`, the default comparers, delegates, `Version` and `Math`.
- Ported code that used spans, generic math or vectors is adapted to arrays (`ArrayView<T>` stands in for the spans
  over arrays and list storage) and per-type code, keeping the observable behavior: the same exceptions and messages,
  the same calls of user callbacks (selectors, comparers, collection members), the same ordering of equal elements.
- Globalization runs in invariant mode, as .NET does with `InvariantGlobalization` set: `CultureInfo.CurrentCulture` is
  the invariant culture, culture-sensitive comparison is ordinal, `IgnoreCase` uses the simple case mapping of
  `CharUnicodeInfo`, and creating any other culture throws `CultureNotFoundException` with .NET's message.
- Top risk 1, async: there is no thread pool. Every suspended `await`, `Task.Run`, `Task.Delay`, `ContinueWith`,
  `CancelAfter` and `Post` creates an OS thread.
- Top risk 2, missing contract surface: a netstandard binary that touches an absent member fails with
  `MissingMethodException`; the thread pool types, file IO, `DateTime` parsing and custom attribute reflection are the
  gaps most programs hit (section 3).
- Top risk 3, VM-coupled gaps: `Type` does not derive from `MemberInfo`, exceptions have no stack traces, strings have
  no NUL terminator (section 2).
- Local time follows the operating system's time-zone rules for each instant (`iron_platform_local_utc_offset`, behind
  `DateTime.LocalUtcOffset` in `corlib/System/DateTime.cs`). Offsets are truncated to whole minutes, and a local time
  that is skipped or repeated by a transition takes the standard offset, as `TimeZoneInfo` does. `TimeZoneInfo` itself
  is absent.
- The current culture flows like .NET's `ExecutionContext` flows it, through `FlowedCultures`
  (`corlib/System/Threading/FlowedCultures.cs`): captured at `Thread.Start`, at task creation and at each `await`, and
  applied where the work runs. Nothing else of the execution context flows yet (no `AsyncLocal<T>`).
- Byte order: the corlib reinterprets values only between types of the same size (floating-point bits, `Interlocked`
  on `float`, `double` and `IntPtr`), which gives the same values on either byte order, and the UTF-16 and UTF-32
  encodings write each byte explicitly (`examples/ByteOrderTest.cs`). `BitConverter` works in the host's byte order,
  which `IsLittleEndian` reports from the runtime (`iron_detect_endian`), as .NET does; `Guid.ToByteArray` and the
  `byte[]` constructor use their fixed little-endian layout, `Guid.GetHashCode` the in-memory one, as .NET;
  `decimal.GetBits` and `DecCalc` never reinterpret memory. `BinaryPrimitives` and `BinaryReader`/`BinaryWriter` are
  absent.
  Nothing has run on a big-endian host yet.
- String hashing is Marvin32 keyed with a per-process random seed, as in .NET (`corlib/System/Marvin.cs`, native loop
  in `src/corlib/string.c`); `String.Intern` and `IsInterned` share the runtime's table of string literals.

## 2. Findings

### [critical] No thread pool: one OS thread per continuation, task, delay and timer
- Category: performance, design, correctness. Status: CONFIRMED.
- Where: `corlib/System/Runtime/CompilerServices/AsyncContinuation.cs` (every await continuation without a custom
  SynchronizationContext, and ThrowAsync); `corlib/System/Threading/Tasks/Task.cs` (Start, ContinueWith, Delay);
  `corlib/System/Threading/CancellationTokenSource.cs` (CancelAfter);
  `corlib/System/Threading/SynchronizationContext.cs` (Post); `corlib/System/Runtime/CompilerServices/YieldAwaitable.cs`
  (Yield).
- Evidence: `for (i<n) await Task.Yield();` takes 28 ms for n=200 and 59 ms for n=400, then never finishes for n=450
  under `ulimit -v 4000000` (25 s timeout). With a 60 GB limit n=1000 takes 867 ms and n=1500 hangs. RSS grows about 31
  KB per await (12.5 MB at 250, 36 MB at 1000), so finished threads are not fully reclaimed. `Task.Run` x500 under the 4
  GB limit exits with code 1, empty stdout and empty stderr. Real .NET runs n=2000 in 10 ms.
- Consequence: any real async workload (a server loop, a pipeline, a retry loop) stops after a few hundred to about a
  thousand suspensions. When thread creation fails the continuation is simply lost, so the awaiting code hangs instead
  of failing.
- Fix: replace the scheduling layer; see section 4 (managed thread pool, one timer thread with a deadline heap,
  continuations queued to the pool or run inline with a stack guard). The thread-lifecycle leak belongs to the native
  threading area but must be fixed too.

### [high] Binaries compiled against the netstandard2.0 reference still miss common members
- Category: contract-mismatch. Status: CONFIRMED.
- Fixed and covered by `examples/BindingShapeTest.cs` (run against the netstandard reference by the probe harness): the
  `Chars` indexers of `String` and `StringBuilder`, Dictionary's public enumerator structs, field-like events
  (`Interlocked.CompareExchange<T>`), the argument exception constructors and `ParamName`, `Interlocked` overloads for
  `float`, `double` and `IntPtr`, `Action`/`Func` up to 16 parameters, `Type.IsSubclassOf`, and the `IFormattable`,
  `IComparable` and `IEquatable<T>` interfaces of the primitives.
- Still absent, so a netstandard binary using them fails with `MissingMethodException` or a type load error:
  `Task.Factory`, `ThreadPool`, `Timer`, `SemaphoreSlim`, `ArraySegment<T>`, `Activator`, `Delegate.DynamicInvoke` and
  `CreateDelegate` (they need the VM to invoke a delegate's runtime `Invoke` through reflection and to bind a delegate
  to a `MethodInfo`), the `Convert.ToDateTime` family, the `String(sbyte*)` constructors, `String.Normalize`,
  `Path`/`File`, `Environment.GetCommandLineArgs`, `Exception.Source`, the binary serialization members of the
  collections (`ISerializable`, `IDeserializationCallback`), `DateTime`/`TimeSpan`/`DateTimeOffset` `Parse`, the public
  `DateTimeFormatInfo` and calendars (an internal invariant `DateTimeFormatInfo` drives formatting),
  `GetDateTimeFormats`, `Type.GetMethod`/`GetConstructor` with a `Binder`.
- Note: the VM resolves every local type of a method before running it, so one unknown type in `Main` fails the program
  before the first statement (with `BadImageFormatException` or `OutOfMemoryException` instead of .NET's
  `TypeLoadException`).

### [high] Exceptions have no stack traces
- Category: correctness. Status: CONFIRMED.
- `Exception.StackTrace` is always null (`corlib/System/Exception.cs`): the VM records no trace at throw. Unhandled
  exceptions are reported like .NET (`Unhandled exception. <ToString()>`, abort) but without the `at ...` lines; so are
  `Environment.FailFast` and a failed `Debug.Assert` (`Process terminated.`, the message, abort).
- `AppDomain.UnhandledException` and `TaskScheduler.UnobservedTaskException` do not exist.
- Fix: stack capture at throw; the two events.

### [high] IsBackground is ignored, so every pending timer thread keeps the process alive
- Category: correctness, performance. Status: CONFIRMED.
- `Task.WhenAny(Task.Delay(50), Task.Delay(4000)).Wait()` returns after 50 ms but the process exits after 4.48 s. `using
  (new CancellationTokenSource(4000)) {}` also holds the process 4.47 s: the CancelAfter thread sleeps the full delay
  even after Dispose (`CancellationTokenSource.cs`, `CancelAfter`).
- Consequence: the common timeout idiom (`WhenAny` with a delay, or a CTS per request with a 30 s timeout) adds the full
  timeout to process exit and parks one thread per call for the whole timeout.
- Fix: timer queue (section 4); cancel the timer entry on Dispose/Cancel; honor `IsBackground` at shutdown.

### [low] TaskCreationOptions.RunContinuationsAsynchronously is discarded
- Category: contract-mismatch. Status: by reading (`corlib/System/Threading/Tasks/Task.cs`). The option is validated
  and then ignored; harmless today only because no continuation runs inline. (`Task<T>.Result` and `Wait` now wrap
  failures in `AggregateException`, an `OperationCanceledException` whose token does not match the task's faults it,
  and `Wait` after `Dispose` works: `examples/SilentFixesTest.cs`.)

### [high] Reflection type hierarchy and names differ from .NET
- Category: correctness, contract-mismatch. Status: CONFIRMED.
- `Type` does not derive from `MemberInfo` (`corlib/System/Type.cs`); a netstandard-compiled `callvirt
  MemberInfo::get_Name` on a Type cannot work. `TypeInfo` is absent. Type objects are native descriptors, so the fix
  needs the VM to hand out a managed `RuntimeType` (see native-corlib).
- `Type.ToString`, `Name`, `FullName` and `Namespace` follow .NET (`examples/TypeNameTest.cs`) on the runtime's name
  writer (`iron_type_append_name`). `FullName` of a constructed generic type carries assembly-qualified arguments with
  this corlib's identity (`corlib, Version=0.0.0.0`), where .NET names `System.Private.CoreLib`.
  `MethodInfo.ToString` does not use .NET's format yet (`PropertyInfo.ToString` does).
- `Type.GetHashCode` hashes `FullName` on every call; a `Dictionary<Type,...>` lookup costs a string hash. Use identity
  hash.
- No custom-attribute reflection at all (`Attribute` has only a constructor; 1/39 members).
- (The access predicates of `MethodBase` and `FieldInfo` now test the access mask: `examples/SilentFixesTest.cs`.)

### [low] String hash codes are recomputed on every call
- Category: performance. Status: by reading. `String.GetHashCode` hashes the whole string in a native call
  (`SpanHelpers.ComputeHash`, Marvin32) without caching it, as .NET does. The
  bulk string operations (search, compare, copy, fill) are native `SpanHelpers` calls; `Concat` allocates once.

### [medium] Async infrastructure allocates heavily even on synchronous paths
- Category: performance, design. Status: CONFIRMED (code + measurement).
- `AsyncTaskMethodBuilder.Create()` eagerly allocates a `TaskCompletionSource`, a `Task<object>` and a `_gate` object
  (`Runtime/CompilerServices/AsyncTaskMethodBuilder.cs`, `Threading/Tasks/Task.cs`). Each suspension adds a box of the
  state machine (re-boxed at every await), a delegate, an `AsyncContinuation`, a `List<Action>` and a thread.
  `Task<T>.TrySetResult` allocates a closure; `Finish` allocates `new Action[0]`; every `GetResult` takes a monitor.
- Measured: awaiting an already completed `Task.FromResult` costs about 135 µs; calling a trivially synchronous `async
  Task<int>` method about 242 µs (a plain loop iteration is about 1 µs).
- `AsyncValueTaskMethodBuilder` always builds a Task (`AsyncValueTaskMethodBuilder.cs`), so `ValueTask` saves nothing.
  `UnsafeOnCompleted` equals `OnCompleted`; there is no `ExecutionContext`, `AsyncLocal<T>`, `TaskScheduler`,
  `TaskFactory`, `Task.Id`, or `IAsyncResult` on Task.
- Semantics that are right: SynchronizationContext capture/restore, `ConfigureAwait(false)`,
  `OperationCanceledException` mapped to Canceled in builders, WhenAll exception aggregation, Unwrap, cancellation
  registration ordering and disposal.

### [low] MemoryStream at the Int32.MaxValue position
- Status: CONFIRMED (`examples/MemoryStreamLimitTest.cs`). `WriteByte` with `Position == int.MaxValue` throws
  `IOException`; .NET 8 and 10 throw `IndexOutOfRangeException` (their length computation overflows before
  `Array.Clear`). Matching it means reproducing that order of checks in `MemoryStream.WriteByte`.

### [medium] Values that differ by platform or are not reference counted
- Status: by reading.
- `Environment.NewLine` and `TextWriter.CoreNewLine` are `"\n"` on every OS (`corlib/System/Environment.cs`,
  `corlib/System/IO/TextWriter.cs`); Windows needs `"\r\n"` from a platform query.
- `SafeHandle.DangerousAddRef/DangerousRelease` do no reference counting, and `Dispose` is not atomic
  (`corlib/System/Runtime/InteropServices/SafeHandle.cs`): a handle can be released while a P/Invoke uses it.
- `Environment.ExitCode`, `ProcessorCount`, `MachineName`, `UserName`, `CommandLine` and `StackTrace` are absent until
  the host and platform layer can report them; they no longer return constants.

### [low] Stopwatch has 1 ms resolution
- Status: CONFIRMED. `Stopwatch.GetTimestamp` reads the platform's monotonic millisecond clock in ticks of 100 ns
  (`corlib/System/Diagnostics/Stopwatch.cs`, `src/corlib/environment.c`), so it no longer wraps, and
  `IsHighResolution` is False. A finer clock needs a platform API.

### [medium] Public surface that is not in the contract, and blind spots in ApiAudit
- Status: CONFIRMED (ApiAudit run with its arguments swapped: 16 extra public types, 76 extra visible members).
- Examples: `protected Task(bool)`, `protected virtual Task.Execute()`, `protected bool Task.Finish(...)` (`Task.cs`);
  `WaitHandle.ValidateTimeout/RemainingTimeout` (`Threading/WaitHandle.cs`); `DateTime.MinTicks/MaxTicks`;
  `MemberInfo.SetHandle`; `Assembly.GetTypeCore`; `WaitHandle.WaitOne(int)` abstract instead of virtual.
- ApiAudit (`tools/ApiAudit/ApiSurface.cs`) compares names and signatures one way only. It does not report extras, wrong
  namespace, base type, implemented interfaces, abstract/virtual/sealed, enum values, constants, or indexer names. It
  therefore missed `get_Item` vs `get_Chars`, `Type` not deriving from `MemberInfo`, primitives lacking
  `IFormattable/IConvertible`.
- Overload families are checked by hand today: `Console`, `TextWriter`, `StringBuilder.Append/Insert`, `Math`, `String`
  and the primitives' `Parse/TryParse/ToString` offer their whole family except the `decimal` members.
- Fix: add the reverse diff as a failing check; record base type, interface list, method flags and literal values in the
  signature strings.

### [low] Smaller items
- `CancellationTokenSource.Unregister` uses `List.Remove`, O(n) per dispose (`CancellationTokenSource.cs`); quadratic
  with many registrations on one long-lived token. Code-evident.
- `Thread._nextId++` and `_started` are not atomic (`Threading/Thread.cs`). PLAUSIBLE only once the global execution
  lock is relaxed; 1600 concurrent constructions gave unique ids today.
- `Array`'s generic interface helpers box every element through `GetValue` (`Array.cs`); so does the non-generic
  `Array.Sort(Array, ...)`, which sorts boxed copies with the same introsort as the generic overloads.
- `string`'s `IConvertible.ToDateTime`, and so `Convert.ChangeType("...", typeof(DateTime))`, throws
  `PlatformNotSupportedException` (`corlib/System/String.cs`): .NET parses with `DateTime.Parse`, which is absent, and
  the `Convert.ToDateTime` family is left out until it exists.
- `Lazy<T>` without a factory creates the value through reflection (`corlib/System/Lazy.cs`,
  `CreateViaDefaultConstructor`) and wraps constructor exceptions in `TargetInvocationException` itself, as .NET's
  `Activator.CreateInstance<T>` does; waiting for another thread's publication sleeps with `Thread.Sleep(0)` where
  .NET spins with `SpinWait`.
- `Random()` of a derived type takes its seed from a process-wide Xoshiro generator under a lock, where .NET uses
  `Random.Shared` (thread-static); both give an unpredictable seed.
- The collector has one generation, so `GC.MaxGeneration` is 0 (.NET: 2) and
  `GC.Collect(2, GCCollectionMode.Aggressive)` throws the `ArgumentException` that .NET reserves for a generation other
  than the maximum (`corlib/System/GC.cs`).
- `Debug` output goes to the platform debug log in one message; .NET on Windows splits messages longer than 4091 UTF-16
  units (`DebugProvider.Windows.cs`), which `corlib/System/Diagnostics/DebugProvider.cs` does not.

### Cross-area observations seen while probing (owners: other reviewers)
- Recursion: `Rec(900)` prints the result and then dumps core; `Rec(2000)` aborts with "double free or corruption"; an
  async recursion of depth 1100 segfaults. .NET handles 20,000.
- Interpreter speed: about 1 µs per simple loop iteration (1M iterations in 938 ms). This is the reason section 4 asks
  for bulk memory operations to be native.
- A global execution lock serializes managed threads.

## 3. Missing features against the .NET Standard 2.0 contract, by priority

P0, blocks typical console programs and most libraries:
- String: `Normalize`/`IsNormalized`, `FormattableString`, the `sbyte*` constructors.
- Numbers: `BigInteger`, `BinaryPrimitives`, `Convert.ToDateTime` (with `DateTime` parsing), `Random.Shared`.
- Console: `ReadKey`, `KeyAvailable`, colors, cursor and window members, `IsOutputRedirected` (needs `isatty`).
- Core types: `ArraySegment<T>`, `WeakReference`, `Activator`,
  `IAsyncResult`, `AsyncCallback`, `IServiceProvider`, `IProgress<T>`, `Uri`, `TimeZoneInfo`.
- Attributes the compilers and libraries emit: `ObsoleteAttribute`, `SerializableAttribute`, `ThreadStaticAttribute`,
  `STAThreadAttribute`, `Debugger*Attribute`, `Assembly*Attribute`,
  `TupleElementNamesAttribute`, `TypeForwardedToAttribute`.
- Exceptions: IO exceptions beyond `IOException`; `Exception.Source`, `TargetSite`, `StackTrace` (and with them the
  dispatch state `ExceptionDispatchInfo` restores in .NET).
- Delegate: `DynamicInvoke`, `CreateDelegate` (VM support requested); the `(object, string)` and `(Type, string)`
  constructors throw `PlatformNotSupportedException`.
- Array and List: `ConvertAll`, `Find*`/`Exists`/`TrueForAll` on `Array`, `Copy` with `long` indexes, `ConstrainedCopy`.
- IO: `Path`, `File`, `Directory`, `FileStream`, `StreamReader/Writer`, `BinaryReader/Writer`, the async members of
  `TextReader`/`TextWriter`, `Environment.GetCommandLineArgs/OSVersion`.

P1, async and threading:
- `ThreadPool`, `Timer`, `TaskScheduler`, `TaskFactory`, `TaskContinuationOptions`, `WhenAll/WhenAny(IEnumerable<>)`,
  `ContinueWith` overloads, `Task.Id/CurrentId/Factory/CreationOptions`, `Parallel`.
- `ExecutionContext`, `AsyncLocal<T>`, `ThreadLocal<T>`, `[ThreadStatic]`, `SemaphoreSlim` (with `WaitAsync`),
  `ManualResetEventSlim`, `SpinWait`, `SpinLock`, `Volatile`, `LazyInitializer`, `ReaderWriterLockSlim`,
  `CountdownEvent`, `Barrier`, `WaitHandle.WaitAny/WaitAll`, `Thread.Yield/SpinWait`,
  `Timeout`.
- `System.Collections.Concurrent` (0/10), `Stream` async members, `Progress<T>`.

P2, LINQ and collections:
- LINQ: the `decimal` overloads of `Sum/Min/Max/Average` (with `Decimal`); `Queryable`, `EnumerableQuery`,
  `System.Linq.Expressions` and `ParallelEnumerable` (they need expression trees and a parallel scheduler). The newer
  .NET operators (`Chunk`, `MinBy`, `DistinctBy`, `TakeLast`, tuple `Zip`, ...) are left out with the contract.
- Collections: `System.Collections.Concurrent`, `ReadOnlyObservableCollection` is present but `INotifyDataErrorInfo`
  and the other `System.ComponentModel` types are not, `IStructuralEquatable` on tuples of the `Tuple` family.

P3, text and globalization: `DateTimeFormatInfo`, calendars, `RegionInfo`, `TextInfo.ToTitleCase`, normalization;
`DateTime/TimeSpan/DateTimeOffset` `Parse*`; `Regex` (0/12). Culture data other than the
invariant culture is out of scope by design (invariant mode, section 1).

P4, reflection and runtime services: `Type : MemberInfo`, `TypeInfo`, custom attributes, `Module`, `Binder`,
`TargetInvocationException` wrapping, `Assembly.Load*` and resources, `AppDomain`, `AppContext`, `GC` (9/28), `Buffer`,
`Marshal` (11/142), `RuntimeHelpers`, `ConditionalWeakTable`.

P5, the remaining 1,300+ types (`System.Xml*`, `System.Data*`, `System.Net*`, `System.ComponentModel*`,
`System.Security*`, `System.IO.Compression`, `System.Linq.Expressions`, ...): separate assemblies, not CoreLib work.

## 4. Redesign recommendations

### Keep, rewrite, delete
- Keep (with the small fixes above): `List<T>`, `Queue<T>`, `Stack<T>`, `HashSet<T>`, `ReadOnlyCollection<T>`,
  `AggregateException`, `CancellationToken*` (swap the list for an intrusive linked list and the per-CTS thread for the
  timer queue), `MemoryStream`, `DateTime/TimeSpan` arithmetic, `EventWaitHandle`, the LINQ operator bodies, and the
  ported text, number, encoding and globalization code.
- Rewrite: Task and builders, scheduling and timers; comparers; the reflection object model (`RuntimeType : TypeInfo :
  Type : MemberInfo`).
- Delete: the protected helper members listed above, and (in the VM) the by-name method fallback.

### Layering between managed code and internal calls
CoreCLR's rule "write it in C#" assumes a JIT. At about 1 µs per interpreted loop iteration, IronNet needs the opposite
split:
- Managed: argument validation, exceptions, object model, policy, anything O(1) per call.
- Native internal calls: every loop over raw memory. In place: `SpanHelpers` (`Memmove`, `Fill`, char search,
  sequence search and compare, hash), `String.FastAllocateString`, integer-to-decimal digits, floating-point digit
  generation and parsing (`Number.FormatDigits`, `Number.DigitsToDouble`), console byte I/O. Still to add:
  `Array.Copy/Clear/Fill/Reverse/IndexOf` fast paths for primitives, UTF-8/UTF-16 transcoding, `SequenceEqual`.
- Interpreter intrinsics (recognized at method-resolution time, executed without a call frame): `String.Length`,
  `String.get_Chars`, `Array.Length`, `Span<T>` indexer and `Length`, `Unsafe.*`, `Interlocked.*`, `Volatile.*`,
  `Math.*`, `object.ReferenceEquals`, `Nullable<T>.HasValue/GetValueOrDefault`,
  `RuntimeHelpers.IsReferenceOrContainsReferences<T>`, `EqualityComparer<T>.Default`, `typeof(T) == typeof(X)`.
- Register internal calls by exact signature in a generated table shared by C and C# (one source of truth; a build step
  fails if an `InternalCall` method has no native entry or the reverse).

### Assembly split and scaling from 295 to 2417 types
1. First make identity and binding strict in the VM: AssemblyRef resolution, `ExportedType` forwarders, exact member
   signatures. Without this, facades cannot work and gaps stay silent.
2. `System.Private.CoreLib.dll` (ours): only what the VM knows by layout or needs for bootstrap, roughly 300 types:
   Object, String, Array, primitives, Enum, Delegate, Exception family, Type/reflection core,
   Thread/Monitor/Interlocked, GC, RuntimeHelpers, Span/Memory, Task core, ThreadPool, basic collections, Encoding
   UTF-8.
3. Facades generated, not written: `netstandard.dll`, `mscorlib.dll`, `System.Runtime.dll`, `System.Collections.dll`,
   `System.Linq.dll`, `System.Threading.Tasks.dll` and so on, containing only `TypeForwardedTo` rows. A small tool (the
   same metadata reader ApiAudit uses) reads the reference assembly and emits a forwarder for each type found in any
   implementation assembly. ApiAudit then audits the closure through forwarders instead of one file.
4. Implementation assemblies above CoreLib: `System.Linq`, `System.Collections`, `System.Collections.Concurrent`,
   `System.Text.RegularExpressions`, `System.Xml`, `System.Net.*`, compiled against our CoreLib.
5. Size reality: about 1,100 of the 2,417 types live in Xml, Data, Net, ComponentModel and Security. Writing them by
   hand is not realistic; they should be imported.

### Reusing dotnet/runtime sources (MIT)
- License: MIT permits it, and AGENTS.md (hard rule 9) allows imports from dotnet/runtime. Each imported file keeps its
  header ("Licensed to the .NET Foundation under one or more agreements. The .NET Foundation licenses this file to you
  under the MIT license.") and names its origin; `THIRD-PARTY-NOTICES.md` lists the files and reproduces the license.
  The recommendation is to import everything that is not VM-coupled, because hand-written code is where the silent
  bugs were.
- Vintage: the imports so far come from tag `v10.0.0`, adapted by hand: generic math, `Span<T>`, `Vector128`,
  UTF-8 `TChar` paths and culture data are removed, digit buffers use arrays, and the code calls the native primitives
  listed above. Each file names its source path in its header and is listed in `THIRD-PARTY-NOTICES.md`.
- Tier A, pure managed, low VM demand (import next): System.Collections.Concurrent, Tuple, Lazy, Random, BitConverter,
  `Decimal` (`Decimal.DecCalc.cs` is fully managed since .NET Core 3.0), DateTime/TimeSpan formatting and parsing,
  Regex in interpreter mode (no Reflection.Emit), Uri, XML, the TPL (`Task.cs`, `TaskScheduler`, `TaskFactory`,
  continuations), `PortableThreadPool` and `TimerQueue` (managed since .NET 6; need only threads, a semaphore and
  Interlocked).
- Tier B, what that code demands from the VM: `Interlocked.CompareExchange<T>`, `Volatile`, `[ThreadStatic]`, `Unsafe`
  (IL-only bodies; the interpreter must support byref arithmetic and `localloc`), `Span<T>`, `RuntimeHelpers`
  (`IsReferenceOrContainsReferences`, `GetHashCode(object)`, `EnsureSufficientExecutionStack`, `InitializeArray`),
  `String.FastAllocateString` and a `ref char` to the first char, `Array` raw data access,
  `Activator.CreateInstance<T>`, `RuntimeType.CreateInstanceForAnotherGenericParameter` (comparer selection), `Enum`
  metadata access, stack trace capture, `GC.KeepAlive/SuppressFinalize/AllocateUninitializedArray`, default interface
  methods if a post-3.0 tag is used.
- Write ourselves: everything in CoreLib that touches object layout, type handles, delegates, reflection, threads, GC,
  exception dispatch, P/Invoke.

### Span<T>, Memory<T> and byref-like types
- Step 1, no VM work: the portable Span from the `System.Memory` netstandard2.0 package (`Pinnable<T>` object + byte
  offset + length). It needs only `Unsafe` IL and is enough to compile and run imported BCL code correctly.
- Step 2, fast Span: a byref field (`ByReference<T>` intrinsic or `ELEMENT_TYPE_BYREF` field signatures). VM
  requirements: interior pointers in locals, arguments and eval stack must be GC roots mapped back to their containing
  object (needs an address-to-object lookup such as a block or brick table); byref-like types never boxed, never fields
  of heap objects, never generic arguments (type-load checks); `stackalloc` buffers excluded from marking; `readonly
  ref` returns; span indexer as an intrinsic with bounds check.
- `Memory<T>`, `ArrayPool<T>`, `MemoryPool<T>` are plain managed code on top.

### Performance techniques inside the corlib
- Dictionary follows .NET's layout (1-based buckets, free list, version bumped only on insert and resize). Still to do,
  for Dictionary and HashSet: `_comparer == null` means default; string keys with a native ordinal hash and equals;
  a multiplicative fast-mod. In this interpreter the dominant cost is the number of calls per probe, so the comparer
  path must be one direct call.
- String: cache the hash (in the object header) once profiles show repeated hashing of the same strings.
- Async: lazy Task creation and cached completed tasks (`Task.CompletedTask`, `Task<bool>`, small ints); the state
  machine box is the Task itself (`AsyncStateMachineBox<TStateMachine> : Task<TResult>`), allocated once on first
  suspension with its `MoveNext` delegate cached; task state in one int updated with `Interlocked.CompareExchange`
  instead of a `_gate` object; continuation slot is a single object that upgrades to a list; continuations run inline
  when the stack guard allows, otherwise go to the pool; a wait event is allocated only by a blocking `Wait`;
  `ValueTask` completes synchronously without a Task; `ExecutionContext` captured only when non-default.
- Thread pool: start with one global queue and a few workers (the execution lock limits parallelism anyway), keep the
  `IThreadPoolWorkItem` shape so work-stealing can come later; blocked workers must release the execution lock and
  trigger worker injection. One timer thread with a deadline min-heap serves `Task.Delay`, `CancelAfter`, `Timer`.
- General: no closures or `params` arrays in corlib hot paths (pass state objects), static cached delegates,
  `Array.Empty<T>()`, `ArrayPool<T>` for transient buffers (`Stream.CopyTo` allocates 81,920 bytes per call, `Stream.cs`
  `CopyTo`).

### Testing
- The examples are built against our corlib and compared with output generated by real .NET. A CTest mode that also
  builds each example against the netstandard reference would make the third leg of the differential probes
  automatic.
- Import the xunit-free parts of dotnet/runtime or Mono corlib tests through a tiny console runner.

## 5. Suggested order of work

1. Thread pool + timer queue + new Task/builders (import the TPL or rewrite along section 4), then
   `ExecutionContext/AsyncLocal`, `SemaphoreSlim`, `ThreadPool`, `Timer`, `TaskScheduler`.
2. `Decimal` (import), `IConvertible`/`TypeCode`/`Convert`/`BitConverter`, and the `decimal` members of `Console`,
   `TextWriter`, `StringBuilder` and `Math`.
3. Enum parsing and formatting over a cached names-and-values primitive; `Tuple`/`Lazy<T>`.
4. Comparer specialization.
5. With VM support: `Type : MemberInfo` (managed `RuntimeType`), stack traces, string NUL terminator; with platform
   support: time zones, `Environment.NewLine`, `ProcessorCount`, `ExitCode`, a high-resolution clock.
6. Assembly split, facade generator, ApiAudit extensions (reverse diff, base types, interfaces, flags), netstandard leg
   of the differential tests in CTest.
7. Import Tier A libraries assembly by assembly, driven by running real netstandard2.0 packages.
