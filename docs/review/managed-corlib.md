# IronNet review: managed-corlib

Scope: all of `corlib/**/*.cs`, `corlib/corlib.csproj`, `tools/ApiAudit`, `tools/ConformanceHost` and
`docs/API-INVENTORY.md`. Method: code reading plus differential probes. Each probe is compiled (a) against IronNet's
corlib and run on IronNet, (b) for real .NET (10) and (c) against the official `netstandard.dll` 2.0.3 reference and run
on IronNet; outputs are compared. Findings that have been fixed are removed from this report; their regression tests
are the examples named in section 2. Paths are relative to the repository root.

## 1. Summary

- The corlib covers 406 of the 2417 types of the .NET Standard 2.0 contract (see `docs/API-INVENTORY.md`). Folders
  follow namespaces and each public type has its own file (arity families such as `Func`, `Action` and `ValueTuple`
  share one). Most of it is ported from dotnet/runtime `v10.0.0` and listed in `THIRD-PARTY-NOTICES.md`: the exception
  family, `String` and its comparison, search and manipulation members, `Char` and the Unicode tables, number
  formatting and parsing for every primitive, `Decimal` (with `DecCalc`), `Convert`, `BitConverter`, `IConvertible`,
  `Enum`, `Tuple`, `Lazy<T>`, `Random`, `Guid`, composite formatting, `FormattableString`, `StringBuilder`, the
  encodings,
  `DateTime`, `DateTimeOffset` and `TimeSpan` formatting (`DateTimeFormat`, `TimeSpanFormat`), `Debug`,
  the invariant-mode globalization types, `TextWriter`/`TextReader`, `Console`, all of `System.Linq.Enumerable`, the
  generic collections (`List`, `Dictionary`, `HashSet`, `Queue`, `Stack`, `LinkedList`,
  `SortedSet`, `SortedDictionary`, `SortedList`), the non-generic ones (`ArrayList`, `Hashtable`, `Queue`, `Stack`,
  `SortedList`, `BitArray`, the `*Base` classes, the comparers), `System.Collections.ObjectModel` (including
  `ObservableCollection` and `KeyedCollection`), `ValueTuple`, the default comparers, delegates, `Version` and `Math`.
- Ported code that used spans, generic math or vectors is adapted to arrays (`ArrayView<T>` stands in for the spans
  over arrays and list storage) and per-type code, keeping the observable behavior: the same exceptions and messages,
  the same calls of user callbacks (selectors, comparers, collection members), the same ordering of equal elements.
- The transcendental functions of `Math` call the platform's C library (`src/corlib/math.c`), as .NET's do, so
  their last bit can differ between platforms, on .NET too (under Wine, the i686 msvcrt's `sinh(1)` differs from
  glibc's in the last digit); `examples/MathFamilyTest.cs` prints them with 15 significant digits. Number
  formatting and parsing do not depend on the C library (native-corlib section 3).
- Globalization runs in invariant mode, as .NET does with `InvariantGlobalization` set: `CultureInfo.CurrentCulture` is
  the invariant culture, culture-sensitive comparison is ordinal, `IgnoreCase` uses the simple case mapping of
  `CharUnicodeInfo`, and creating any other culture throws `CultureNotFoundException` with .NET's message.
- Async runs on a managed thread pool (`corlib/System/Threading/ThreadPool.cs`: one global queue, background workers,
  starvation-driven injection) and a timer queue (`TimerQueue.cs`: one background thread over a min-heap of due times).
  The default `TaskScheduler` queues tasks to the pool (a `LongRunning` one gets a thread of its own); `Task.Yield`,
  `SynchronizationContext.Post` and `ThrowAsync` queue to it directly.
  The first await continuation of a completing task runs on the completing thread when that thread may run it and
  `RuntimeHelpers.TryEnsureSufficientExecutionStack` allows, as in .NET; the others are queued to the pool, posted
  to their captured context or started on their captured scheduler first (a posted continuation runs without making
  the context current, as in .NET).
  `Task.Delay`, `CancelAfter` and `Timer` are timers of the queue (`examples/ThreadPoolTimerTest.cs`). Queuing throws
  only when the item could not be queued (`Task.Start` then faults the task); a worker or timer thread that cannot
  start once it is queued is retried by the starvation check or the next queued item, and a task runs only from
  `WaitingToRun`, so it never runs after completing. CTest cannot make thread creation fail, so this path is covered
  by review and by a manual run under an `RLIMIT_NPROC` of 1.
- `SemaphoreSlim` is dotnet/runtime's: its validation, asynchronous waiters served in FIFO order whose continuations
  never run inside `Release`, a blocking `Wait` that queues behind asynchronous waiters, and the faulted task .NET
  returns for a `WaitAsync` timeout outside the timer range (the waiter then stays queued and takes a released count).
  It does not spin before blocking, and a timed or cancelable `WaitAsync` waits with `Task.WhenAny` over the waiter
  and a `Task.Delay` where .NET 10 uses `Task.WaitAsync`. `Semaphore` throws `SemaphoreFullException` and .NET's
  argument exceptions, and `Task.Delay` takes .NET's timer range, up to 4294967294 ms
  (`examples/SemaphoreSlimTest.cs`). Instructions per operation on a Release build (callgrind): uncontended `Wait` and
  `Release` 43.6K, against 4.7K for a `lock` block, measured while their value-type locals and exception clauses kept
  them on the old interpreter (IronIR now translates both; not measured again); `WaitAsync` completed by `Release` and
  waited for 77K; a
  timed `WaitAsync` completed the same way 455K, mostly the linked token source, the delay timer and the pool hop.
- `GCHandle`, `WeakReference` and `WeakReference<T>` hold handles of the collector's handle table (`src/gc/handles.c`)
  through the internal calls of `src/corlib/marshal.c`. Pinning follows .NET's rule (an object that holds references,
  a `Type` included, is refused), and `AddrOfPinnedObject` gives the first element, character or field. A handle
  value that is not a live managed handle (freed, stale after reuse until the slot's generation counter wraps, which
  takes 256 reuses on 32-bit targets, or forged) makes `Target`, `Free` and `AddrOfPinnedObject` throw
  `InvalidOperationException`; .NET's behavior is undefined there (it returns null or reads freed memory). A
  `WeakReference` or `WeakReference<T>` frees its handle in its finalizer, so an embedder that turns
  `enable_finalization` off keeps one handle-table slot per weak reference ever created; the serialization
  members are absent with the rest of `System.Runtime.Serialization` (`examples/GCHandleTest.cs`,
  `examples/WeakReferenceTest.cs`).
- Top risk 1, async cost: IronIR does not translate the `volatile.` prefix, so every `Task` member that touches a
  volatile field runs on the old interpreter (section 2); `Parallel` is absent (section 3).
- Top risk 2, missing contract surface: a netstandard binary that touches an absent member fails with
  `MissingMethodException`; file IO, `DateTime` parsing and custom attribute reflection are the gaps
  most programs hit (section 3).
- Top risk 3, VM-coupled gaps: `Type` does not derive from `MemberInfo`, exceptions have no stack traces, strings have
  no NUL terminator (section 2).
- Local time follows the operating system's time-zone rules for each instant (`iron_platform_local_utc_offset`, behind
  `DateTime.LocalUtcOffset` in `corlib/System/DateTime.cs`). An offset keeps the hours and minutes of its difference
  from the base offset and stays within 14 hours of UTC, as the TZif reader of `TimeZoneInfo` does (local mean time
  across the date line included). A local time that is skipped or repeated by a transition takes the standard offset,
  except one converted from a UTC instant in the repeated hour, which keeps the daylight offset through .NET's
  ambiguous-DST kind, so it converts back to the same instant (`examples/LocalTimeTest.cs`). `TimeZoneInfo` itself is
  absent.
- `ExecutionContext` and `AsyncLocal<T>` are dotnet/runtime's (`ExecutionContext.cs`, `AsyncLocal.cs`): an immutable
  context of `AsyncLocal` values whose default is a shared instance (null in the thread), captured without allocating
  when nothing changed. It flows where .NET flows it: `Thread.Start`, `ThreadPool.QueueUserWorkItem`, task creation
  (so `Task.Run` and `ContinueWith`), every `await` (the state-machine box records the context of each await, and an
  awaiter's `OnCompleted`, unlike `UnsafeOnCompleted`, captures it too), `Timer` callbacks and
  `CancellationToken.Register` (whose `useSynchronizationContext` overloads send the callback to the captured
  context). The Unsafe paths and a suppressed flow capture nothing. An async method, a task or `ExecutionContext.Run`
  that changes a value does not change the caller's; the pool's and the timer's own threads start on the default
  context, and a worker returns to it after each work item. The current cultures are `AsyncLocal` values whose
  change handlers keep the `Thread`'s culture fields, as .NET's thread-static ones (`examples/ExecutionContextTest.cs`,
  `examples/CultureFlowTest.cs`).
  Known divergence to undo: the box's `MoveNext` and the builders' `Start` restore the contexts without .NET's
  `try`/`finally`, written while IronIR did not translate methods with exception clauses; a builder that throws
  (misuse) therefore leaves them changed. IronIR now runs exception clauses, so .NET's `try`/`finally` can come back
  (section 2). Other differences: there is no
  serialization member;
  `Thread.UnsafeStart` and `CancellationToken.UnsafeRegister(Action<object>, object)` are internal (public in .NET,
  absent from .NET Standard 2.0), and the overloads taking an `Action<object, CancellationToken>` are absent.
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

### [high] Binaries compiled against the netstandard2.0 reference still miss common members
- Category: contract-mismatch. Status: CONFIRMED.
- Fixed and covered by `examples/BindingShapeTest.cs` (run against the netstandard reference by the probe harness): the
  `Chars` indexers of `String` and `StringBuilder`, Dictionary's public enumerator structs, field-like events
  (`Interlocked.CompareExchange<T>`), the argument exception constructors and `ParamName`, `Interlocked` overloads for
  `float`, `double` and `IntPtr`, `Action`/`Func` up to 16 parameters, `Type.IsSubclassOf`, and the `IFormattable`,
  `IComparable` and `IEquatable<T>` interfaces of the primitives. Also fixed: the equality operators of the reflection
  types, `DateTimeOffset`'s implicit conversion from `DateTime`, unary plus on `TimeSpan`,
  `DateTime.IsDaylightSavingTime` and `Thread.CurrentCulture`/`CurrentUICulture` (`examples/ContractOperatorsTest.cs`);
  `Delegate.CreateDelegate`, `MethodInfo.CreateDelegate` and `DynamicInvoke` (`examples/DelegateCreateTest.cs`,
  `examples/MethodInvokeTest.cs`); `Type.TypeHandle`, `GetTypeHandle`, `TypeInitializer` and
  `RuntimeHelpers.RunClassConstructor` (`examples/ReflectionHidingTest.cs`).
- Still absent, so a netstandard binary using them fails with `MissingMethodException` or a type load error:
  `Task.Factory`, `ArraySegment<T>`, `Activator`, the `Convert.ToDateTime` family, the `String(sbyte*)` constructors,
  `String.Normalize`, `Path`/`File`, `Environment.GetCommandLineArgs`, `Exception.Source`, the binary serialization
  members of the collections (`ISerializable`, `IDeserializationCallback`), `DateTime`/`TimeSpan`/`DateTimeOffset`
  `Parse`, the public `DateTimeFormatInfo` and calendars (an internal invariant `DateTimeFormatInfo` drives
  formatting), `GetDateTimeFormats`, `Type.GetMethod`/`GetConstructor` with a `Binder`.
- Note: the VM resolves every local type of a method before running it, so one unknown type in `Main` fails the program
  before the first statement (with `BadImageFormatException` or `OutOfMemoryException` instead of .NET's
  `TypeLoadException`).

### [high] Exceptions have no stack traces
- Category: correctness. Status: CONFIRMED.
- `Exception.StackTrace` is always null (`corlib/System/Exception.cs`): the VM records no trace at throw. Unhandled
  exceptions are reported like .NET (`Unhandled exception. <ToString()>`, abort) but without the `at ...` lines; so are
  `Environment.FailFast` and a failed `Debug.Assert` (`Process terminated.`, the message, abort).
- `AppDomain.UnhandledException` does not exist.
- Fix: stack capture at throw; the event.

### [high] Reflection type hierarchy and names differ from .NET
- Category: correctness, contract-mismatch. Status: CONFIRMED.
- `Type` does not derive from `MemberInfo` (`corlib/System/Type.cs`); a netstandard-compiled `callvirt
  MemberInfo::get_Name` on a Type cannot work. `TypeInfo` is absent. Type objects are native descriptors, so the fix
  needs the VM to hand out a managed `RuntimeType` (see native-corlib).
- `Type.ToString`, `Name`, `FullName` and `Namespace` follow .NET (`examples/TypeNameTest.cs`) on the runtime's name
  writer (`iron_type_append_name`). `FullName` of a constructed generic type carries assembly-qualified arguments with
  this corlib's identity (`corlib, Version=0.0.0.0`), where .NET names `System.Private.CoreLib`.
  `MethodInfo.ToString` does not use .NET's format yet (`PropertyInfo.ToString` does), so neither does the message of
  an `AmbiguousMatchException`.
- `MemberInfo.ReflectedType` returns `DeclaringType`: members are not told apart by the type they were obtained from, so
  `typeof(Derived).GetMethod("M") == typeof(Base).GetMethod("M")` is True for an inherited `M` (False on .NET, whose
  members carry the reflected type). The fix gives the runtime member objects a reflected type, set by each lookup.
- The type loader does not know byref-like types: `MakeArrayType` of `TypedReference` (or a `ref struct`) and
  `Array.CreateInstance` of one succeed where .NET throws `TypeLoadException` and `NotSupportedException`. Arrays of
  pointers cannot be created with `Array.CreateInstance` (.NET can).
- `Type.GetHashCode` hashes `FullName` on every call; a `Dictionary<Type,...>` lookup costs a string hash. Use identity
  hash.
- No custom-attribute reflection at all (`Attribute` has only a constructor; 1/39 members).
- (The access predicates of `MethodBase` and `FieldInfo` now test the access mask: `examples/SilentFixesTest.cs`.)

### [low] String hash codes are recomputed on every call
- Category: performance. Status: by reading. `String.GetHashCode` hashes the whole string in a native call
  (`SpanHelpers.ComputeHash`, Marvin32) without caching it, as .NET does. The
  bulk string operations (search, compare, copy, fill, character splitting) are native `SpanHelpers` calls, and so
  are the ASCII runs of the ignore-case comparisons and case mappings (`Globalization/Ordinal.cs` hands each code unit
  outside ASCII to the managed Unicode path); `Concat` allocates once (`examples/StringIgnoreCaseTest.cs`).

### [medium] Async costs
- Category: performance. Status: CONFIRMED (code + measurement).
- In place, as in .NET (`Runtime/CompilerServices/AsyncTaskMethodBuilderOfTResult.cs`, `AsyncStateMachineBox.cs`,
  `Threading/Tasks/TaskCache.cs`): a builder creates its task only when it needs one. A method that completes
  synchronously returns the task of `Task.FromResult`: `Task.CompletedTask` for an `async Task`, a cached task for
  `bool`, for `int` in [-1, 9) and for the null of a reference type, otherwise one new task. A method that suspends
  allocates, at its first suspension, one box that is its task and holds the state machine, and one `MoveNext`
  delegate; each suspension then adds one `AsyncContinuation`. An `OperationCanceledException` thrown by an async
  method is the exception that awaiting rethrows. The `ValueTask<T>` of a method that completes synchronously holds
  its result without a task (`examples/AsyncBuilderTest.cs`). The stack guard answers on the main thread and on
  threads started with a `maxStackSize` (`examples/StackGuardTest.cs`). On a 512 KiB thread it already reports too
  little stack at the first frame of a method the old interpreter runs, where .NET allows thousands of frames, because
  the old engine's margin (32 times the largest native call seen) takes most of such a stack; the example uses 2 and
  4 MiB.
- The TPL is dotnet/runtime's (`Threading/Tasks/Task.cs`, `TaskOfTResult.cs`, `TaskContinuation.cs`,
  `TaskFactory.cs`, `TaskFactoryOfTResult.cs`, `TaskScheduler.cs`, `TaskCompletionSource.cs`,
  `TaskExceptionHolder.cs`): state flags updated with `Interlocked.CompareExchange`, contingent properties (token,
  completion event, exception holder, children) created on first use, a continuation slot that holds one continuation
  and becomes a list for more, the creation and continuation options with their validation, attached children,
  `TaskScheduler.Default`, `Current` and `FromCurrentSynchronizationContext` with inlining through
  `TryExecuteTaskInline`, `TaskFactory` and `TaskFactory<TResult>` (`StartNew`, `FromAsync`, `ContinueWhenAll`,
  `ContinueWhenAny`), and `UnobservedTaskException`, raised by the finalizer of the exception holder of a faulted task
  nobody observed. Completion runs the continuations in .NET's two passes: `ContinueWith` tasks without
  `ExecuteSynchronously` are queued first and every await continuation but the first is scheduled, then the rest run;
  inline only without `RunContinuationsAsynchronously` and with enough stack, and an await continuation only where
  .NET's `IsValidLocationForInlining` allows (its captured context current, or no context and no scheduler but the
  default ones). `examples/TaskContinueWithTest.cs`, `TaskFactoryTest.cs`, `TaskMembersTest.cs`,
  `TaskSchedulerTest.cs` and `UnobservedTaskExceptionTest.cs` cover the families, options, validation and messages.
- Adaptations: the current task is a field of `Thread`. A blocking wait waits on a monitor that the first waiter
  creates and completion pulses, where .NET spins and then waits on a `ManualResetEventSlim`; waiting for a
  completion another thread reserved blocks on it too. `AsyncContinuation` is .NET's `AwaitTaskContinuation` family
  in one class (synchronization context, scheduler or thread pool). The default scheduler queues to the pool's one
  global queue, so a queued task cannot be taken back: `Wait` on a task that is already queued never runs it inline,
  where .NET runs it when it is still in the waiting pool thread's local queue. `FromAsync` over an `IAsyncResult`
  waits for the handle of a pending operation on a background thread of its own (there is no
  `RegisterWaitForSingleObject`). Exceptions are stored without `ExceptionDispatchInfo`, and there is no event
  tracing or debugger notification.
- Instructions per operation on a Release build (`perf stat`, user space, all threads): awaiting a completed
  `Task<int>` 6.6K, `Task.Yield` awaited 16.3K, one link of a `ContinueWith` chain 92K, `Task.Run` 73K, an await
  completed by `TrySetResult` on another thread 47.6K, one task of a `WhenAll` 36.7K. Most of it is the old
  interpreter: IronIR does not translate the `volatile.` prefix yet, so every member that reads or writes the volatile
  fields of `Task` (`m_stateFlags`, `m_contingentProperties`, `m_continuationObject`, volatile as in .NET) runs on the
  old engine. With that prefix translated (measured with a local runtime change that ignores it, valid on x86-64 only)
  the same operations cost 3.1K, 15K, 26K, 25.5K, 19.7K and 8.8K.
- Remaining differences: `Task.FromResult` does not cache the default of other value types or the null of
  `Nullable<T>`, which .NET does, so `ReferenceEquals` of two such tasks is False here. `Parallel` and
  `ConcurrentExclusiveSchedulerPair` are absent.
- Known divergence to undo: `AsyncStateMachineBox.MoveNext` and `AsyncContinuation.Start` (the builders' `Start`)
  restore the ExecutionContext and SynchronizationContext without the `try`/`finally` of .NET's
  `ExecutionContext.RunInternal` and `AsyncMethodBuilderCore.Start`, and `Task.ExecuteWithThreadLocal` and
  `AsyncContinuation.RunInline` restore the contexts and the current task the same way (the delegate's exceptions are
  caught there, so only a failing completion or rethrow leaves them changed). It was a workaround for IronIR, which
  now translates finally clauses; all four are to get .NET's `try`/`finally` back.
- Delegates: with `AsyncCallback` and `IAsyncResult` present, the compiler gives every delegate `BeginInvoke` and
  `EndInvoke`; the VM implements only the constructor and `Invoke`, so calling them fails with a native error where
  .NET throws `PlatformNotSupportedException` (VM side, planned in design/ironir.md).
- Semantics that are right: `Task<T>.Result` and `Wait` wrap failures in `AggregateException`, an
  `OperationCanceledException` whose token does not match the task's faults it, and `Wait` after `Dispose` works
  (`examples/SilentFixesTest.cs`); SynchronizationContext capture/restore, `ConfigureAwait(false)`,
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
- Status: CONFIRMED (ApiAudit run with its arguments swapped: 19 public types and 365 member signatures that the
  reference does not declare, members of newer .NET versions included).
- Examples: `DateTime.MinTicks/MaxTicks`; `MemberInfo.SetHandle`; `Assembly.GetTypeCore`; `WaitHandle.WaitOne(int)`
  abstract instead of virtual.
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
- `Lazy<T>` without a factory creates the value through `ConstructorInfo.Invoke` (`corlib/System/Lazy.cs`,
  `CreateViaDefaultConstructor`), which wraps constructor exceptions in `TargetInvocationException` as .NET's
  `Activator.CreateInstance<T>` does; waiting for another thread's publication sleeps with `Thread.Sleep(0)` where
  .NET spins with `SpinWait`.
- `MethodBase.Invoke` checks and converts its arguments as .NET does (`corlib/System/Reflection/InvokeUtils.cs`) but
  has no `Binder`, `BindingFlags` or culture overload, and no pointer arguments.
- A local time inside a day a zone skipped by moving across the date line (Pacific/Apia, 2011-12-30) takes the offset
  before the jump; .NET takes the one after.
- `Environment.FailFast(null)` writes CoreCLR's default text; the fatal tests compare only the first line of standard
  error, so that text has no regression test.
- `Random()` of a derived type takes its seed from a process-wide Xoshiro generator under a lock, where .NET uses
  `Random.Shared` (thread-static); both give an unpredictable seed.
- The collector has one generation, so `GC.MaxGeneration` is 0 (.NET: 2) and
  `GC.Collect(2, GCCollectionMode.Aggressive)` throws the `ArgumentException` that .NET reserves for a generation other
  than the maximum (`corlib/System/GC.cs`).
- `Assembly.Load(string)` and `Load(AssemblyName)` parse and format display names as .NET does (ported
  `AssemblyNameParser`, `AssemblyNameFormatter`, `AssemblyName`) and bind through the loader
  (`iron_domain_bind_assembly`); `examples/AssemblyLoadTest.cs`. Differences: the contract facades (`mscorlib`,
  `netstandard`, `System.Runtime`) bind to the corlib itself, so `Assembly.Load("netstandard") ==
  typeof(object).Assembly` is True (False on .NET, which loads facade assemblies); `RuntimeAssembly.GetName()` leaves
  `CodeBase` null, `HashAlgorithm` None and `ProcessorArchitecture` None (.NET: a file URI, SHA1, MSIL). A culture other
  than the neutral one throws `CultureNotFoundException`, as .NET does in invariant globalization mode (both sides of
  the tests run in that mode). The text of `FileLoadException` for an HRESULT comes from a table of the codes the loader
  uses; other codes get the generic "Error N (0xN)" form, where CoreCLR may find a system message.
- A `Timer` that is no longer referenced keeps firing until it is disposed: the timer queue holds it, where .NET lets
  the collector reclaim it and stop it (`corlib/System/Threading/Timer.cs`).
- `BitArray.LeftShift`/`RightShift` and `SortedSet.TryGetValue` are public beyond .NET Standard 2.0; they are kept
  because they behave as .NET's members (`examples/BitArrayShiftTest.cs`).
- `Debug` output goes to the platform debug log in one message; .NET on Windows splits messages longer than 4091 UTF-16
  units (`DebugProvider.Windows.cs`), which `corlib/System/Diagnostics/DebugProvider.cs` does not.

### Cross-area observations seen while probing (owners: other reviewers)
- Recursion: `Rec(900)` prints the result and then dumps core; `Rec(2000)` aborts with "double free or corruption"; an
  async recursion of depth 800 ends with `Stack overflow.` on a Debug build (depth 500 completes). .NET handles 20,000.
- Converting a NaN, an infinity or an out-of-range floating-point value to an integer does not saturate as .NET 9 and
  later do on every platform (`(long)double.NaN` is 0 on .NET, `long.MinValue` here); so `DateTime.AddDays(double.NaN)`
  throws where .NET returns the same date.
- Interpreter speed: about 1 µs per simple loop iteration (1M iterations in 938 ms). This is the reason section 4 asks
  for bulk memory operations to be native.
- A global execution lock serializes managed threads.

## 3. Missing features against the .NET Standard 2.0 contract, by priority

P0, blocks typical console programs and most libraries:
- String: `Normalize`/`IsNormalized`, the `sbyte*` constructors.
- Numbers: `BigInteger`, `BinaryPrimitives`, `Convert.ToDateTime` (with `DateTime` parsing), `Random.Shared`.
- Console: `ReadKey`, `KeyAvailable`, colors, cursor and window members, `IsOutputRedirected` (needs `isatty`).
- Core types: `ArraySegment<T>`, `Activator`, `IServiceProvider`, `IProgress<T>`, `Uri`, `TimeZoneInfo`.
- Attributes the compilers and libraries emit: `ObsoleteAttribute`, `SerializableAttribute`, `STAThreadAttribute`,
  `Debugger*Attribute`, `Assembly*Attribute`, `TupleElementNamesAttribute`, `TypeForwardedToAttribute`.
  (`ThreadStaticAttribute` exists and the type loader gives the fields it marks one copy per thread;
  `FieldInfo.GetValue`/`SetValue` reach the calling thread's copy, `examples/ThreadStaticReflectionTest.cs`.)
- Exceptions: IO exceptions beyond `IOException`, `FileNotFoundException` and `FileLoadException`;
  `Exception.Source`, `TargetSite`, `StackTrace` (and with them the dispatch state `ExceptionDispatchInfo` restores in
  .NET).
- Delegate: the `(object, string)` and `(Type, string)` constructors throw `PlatformNotSupportedException`; binary
  serialization (`GetObjectData`) is absent.
- Array and List: `ConvertAll`, `Find*`/`Exists`/`TrueForAll` on `Array`, `Copy` with `long` indexes, `ConstrainedCopy`.
- IO: `Path`, `File`, `Directory`, `FileStream`, `StreamReader/Writer`, `BinaryReader/Writer`, `Stream.BeginRead`/
  `EndRead`/`BeginWrite`/`EndWrite`, `Environment.GetCommandLineArgs/OSVersion`. The async
  members of `TextReader`, `TextWriter`, `Stream` and their string and memory subclasses are in place
  (`examples/AsyncIoTest.cs`).

P1, async and threading:
- `ThreadPool.RegisterWaitForSingleObject` (and `RegisteredWaitHandle`), `Parallel` and its option, state and result
  types, `ConcurrentExclusiveSchedulerPair`.
- `ThreadLocal<T>`, `[ThreadStatic]`, `ManualResetEventSlim`, `SpinWait`,
  `SpinLock`, `Volatile`, `LazyInitializer`, `ReaderWriterLockSlim`, `CountdownEvent`, `Barrier`,
  `WaitHandle.WaitAny/WaitAll`, `Thread.Yield/SpinWait`, `Timeout`.
- `System.Collections.Concurrent` (0/10), `Progress<T>`.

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
`MemberInfo.ReflectedType`, `Assembly.Load(byte[])`, `LoadFrom`, `LoadFile` and resources, `AppDomain`, `AppContext`,
`GC` (9/28), `Buffer`, `Marshal` (11/142), `RuntimeHelpers`, `ConditionalWeakTable`.

P5, the remaining 1,300+ types (`System.Xml*`, `System.Data*`, `System.Net*`, `System.ComponentModel*`,
`System.Security*`, `System.IO.Compression`, `System.Linq.Expressions`, ...): separate assemblies, not CoreLib work.

## 4. Redesign recommendations

### Keep, rewrite, delete
- Keep (with the small fixes above): `List<T>`, `Queue<T>`, `Stack<T>`, `HashSet<T>`, `ReadOnlyCollection<T>`,
  `AggregateException`, `CancellationToken*` (swap the list for an intrusive linked list and the per-CTS thread for the
  timer queue), `MemoryStream`, `DateTime/TimeSpan` arithmetic, `EventWaitHandle`, the LINQ operator bodies, and the
  ported text, number, encoding and globalization code.
- Rewrite: Task and builders; the reflection object model (`RuntimeType : TypeInfo : Type : MemberInfo`).
- Delete: the protected helper members listed above, and (in the VM) the by-name method fallback.

### Layering between managed code and internal calls
CoreCLR's rule "write it in C#" assumes a JIT. At about 1 µs per interpreted loop iteration, IronNet needs the opposite
split:
- Managed: argument validation, exceptions, object model, policy, anything O(1) per call.
- Native internal calls: loops over raw memory long enough to repay the call (an internal call with pinned
  arguments costs more than a short loop that IronIR runs: a native digit scan made `int.Parse` 4.8 µs, the managed
  loop 2.3 µs, so per-number digit loops stay managed). The ASCII loops of the ignore-case operations stay native: by
  callgrind, `ToUpperInvariant` of 5 letters costs about 28K instructions with the internal call and 54K with a
  managed loop, of 200 letters 32K and 1M, and `Equals` with `OrdinalIgnoreCase` 9K and 38K at 5 code units. In
  place: `SpanHelpers` (`Memmove`, `Fill`, char search, sequence search and compare, hash, ASCII case mapping and
  ignore-case prefix), `String.FastAllocateString`, integer-to-decimal digits, floating-point digit generation and
  parsing (`Number.FormatDigits`, `Number.DigitsToDouble`), console byte I/O. Still to add:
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
  Regex in interpreter mode (no Reflection.Emit), Uri, XML, `Parallel`, `PortableThreadPool` and `TimerQueue`
  (managed since .NET 6; need only threads, a semaphore and Interlocked).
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
- Default comparers avoid boxing: the enum comparers read the value in place as its underlying type
  (`Enum.ToRawValue`, as CoreCLR's `EnumCompareTo` intrinsic reinterprets it), and the value-type instances of the
  generic comparers skip the null tests that would box. `ObjectEqualityComparer<T>` still boxes a value-type argument
  for `Equals(object)`, as on .NET. `Enum.ToRawValue` reads a byte- or short-backed enum through a byref to its
  argument; byrefs to narrow slots address the value's own bytes on both byte orders (`examples/SmallRefTest.cs`).
  Enums backed by `char` or `bool` (IL only) are not supported by any `Enum` operation, the comparers included.
- `Array.Sort`, `List<T>.Sort` and `BinarySearch` with the default comparer of an `IComparable<T>` type go to
  `GenericArraySortHelper` (direct `CompareTo`, the NaN pre-pass of floating-point keys, the bounded scans of the
  keys-alone sort), as .NET does. A comparer whose results are inconsistent gets .NET's `ArgumentException` where .NET's
  partition scan would leave its span, and never moves elements outside the sorted range
  (`examples/SortDefaultComparerTest.cs`).
- String: cache the hash (in the object header) once profiles show repeated hashing of the same strings.
- Async: the task layout, continuation policy and execution context of .NET are in place (section 2). Adding the
  context changed the instructions per operation on a Release build (callgrind) as follows: an async method that
  completes synchronously 19.0K to 14.5K, an `await Task.Yield()` 69.0K to 58.9K (58.8K with an `AsyncLocal` value
  set), an await completed inline by `SetResult` 104.1K to 91.8K, `QueueUserWorkItem` and a wait 65.4K to 60.0K, and
  `Task.Run` with `Wait` 103.5K to 105.8K.
- Thread pool: one global queue and a few workers (the execution lock limits parallelism anyway), with the internal
  `IThreadPoolWorkItem` shape so work-stealing can come later; a worker blocked in a wait releases the execution lock
  and the starvation check injects another. One timer thread with a deadline min-heap serves `Task.Delay`,
  `CancelAfter`, `Timer` and the starvation check. In place; the minimum is 2 workers, since the runtime has no
  processor count to report (`ThreadPool.GetMinThreads`).
- General: no closures or `params` arrays in corlib hot paths (pass state objects), static cached delegates,
  `Array.Empty<T>()`, `ArrayPool<T>` for transient buffers (`Stream.CopyTo` allocates 81,920 bytes per call, `Stream.cs`
  `CopyTo`).

### Testing
- The examples are built against our corlib and compared with output generated by real .NET. A CTest mode that also
  builds each example against the netstandard reference would make the third leg of the differential probes
  automatic.
- Import the xunit-free parts of dotnet/runtime or Mono corlib tests through a tiny console runner.

## 5. Suggested order of work

1. `Parallel`, `ConcurrentExclusiveSchedulerPair` and `ThreadPool.RegisterWaitForSingleObject`.
2. `Decimal` (import), `IConvertible`/`TypeCode`/`Convert`/`BitConverter`, and the `decimal` members of `Console`,
   `TextWriter`, `StringBuilder` and `Math`.
3. Enum parsing and formatting over a cached names-and-values primitive; `Tuple`/`Lazy<T>`.
4. Composite formatting and the general number paths. Integer parsing in the `NumberStyles.Integer` styles takes
   .NET's fast path (`int.Parse` of five digits about 2.3 µs on a Release build), and floating-point digits are cheap
   (`double.ToString()` about 7 µs). What remains is the number of managed calls per format item (`string.Format`
   with two arguments about 17 µs), the grouped layouts (`ToString("N2")`) and the general parse path of the other
   styles and of `double.Parse` (about 6 µs).
5. With VM support: `Type : MemberInfo` (managed `RuntimeType`), stack traces, string NUL terminator; with platform
   support: time zones, `Environment.NewLine`, `ProcessorCount`, `ExitCode`, a high-resolution clock.
6. Assembly split, facade generator, ApiAudit extensions (reverse diff, base types, interfaces, flags), netstandard leg
   of the differential tests in CTest.
7. Import Tier A libraries assembly by assembly, driven by running real netstandard2.0 packages.
