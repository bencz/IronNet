# IronNet review: threading-platform

Scope: `include/iron/thread.h`, `src/runtime/monitor.c`, `src/core/platform.c`, `src/platform/*`,
`include/iron/platform.h`, `src/corlib/threading.c`, `src/corlib/environment.c`, the execution lock and thread contexts
in `src/runtime/exec.c` / `exec_method.c` / `statics.c`, and the managed side that drives them
(`corlib/System/Threading/*`, `AsyncContinuation.cs`, `Environment.cs`).

Probes ran on: the prebuilt Debug build, my own Release, ThreadSanitizer, `-m32` and mingw (i686 + x86_64, under wine)
builds, and real .NET 8 for comparison. Big-endian and macOS/BSD/AIX findings are from code reading only.

## 1. Summary

- **There is a global interpreter lock, and no parallel execution.** `execution_lock` (a plain `iron_mutex`) is held
  while a thread runs IL. After each batch of `IRON_EXECUTION_QUANTUM` (4,096) instructions, in any frame, the thread
  hands it to a waiting thread (`iron_exec_yield_execution`), so a spin-wait inside a called method lets the other
  threads run.
- **Blocking calls release the lock by hand.** `Sleep`, `Join`, monitor waits and console reads suspend it around their
  wait; each new blocking internal call must do the same.
- **Thread lifecycle is not .NET-compatible.** Background threads block process exit forever and a concurrent `Join`
  kills the process. A finished thread releases its roots, evaluation stack and frame memory, but its context and native
  handle stay until the runtime shuts down.
- **Async is one OS thread per event.** Every `Task.Run`, `Task.Delay`, `CancelAfter` and non-inline `await`
  continuation creates a thread that is never joined. A 32-bit process dies or hangs after roughly 250-400 of them.
- **Monitors are fat-only.** Each locked object gets a malloc'd mutex plus two condvars, behind a global lookup lock,
  and the GIL is dropped and retaken even when uncontended. `Wait` reports "signaled" after a timeout; misuse errors
  kill the process instead of throwing.
- **Absent from the area:** `[ThreadStatic]`, ThreadPool, Timer, `Volatile`, `SpinWait`, the `*Slim` primitives,
  `WaitAny`/`WaitAll`, `Interrupt`, safepoints, and a finalizer thread.
- **Platform layer is small and sound.** The build selects one OS backend (`src/platform/posix`, `windows`) and one
  compiler backend (`gnu`, `msvc`); the Windows backend compiles and runs with mingw for both word sizes. The LE readers
  are inline, byte-wise and correct on every byte order and alignment. Weak spots: every atomic is seq_cst, and timed
  waits use the wall clock.
- **Local time zone.** `iron_platform_local_utc_offset` gives the UTC offset and daylight-saving state of the local
  zone at any instant. POSIX takes them from `localtime_r`, with `tm_gmtoff` (`tm_offset_gmtoff.c`) or, where `struct
  tm` lacks it, the difference with `gmtime_r` (`tm_offset_calendar.c`), chosen by `cmake/IronPlatform.cmake`; an
  instant outside a 32-bit `time_t` takes the offset of the nearest one it holds. Windows uses
  `SystemTimeToTzSpecificLocalTimeEx` and `GetTimeZoneInformationForYear` with the dynamic zone; instants before
  1601-01-02 take the offset of that day. Under wine the rules for years long past differ from the system's tzdata.
- **Debug output.** `iron_platform_debug_log` writes text where .NET sends `System.Diagnostics.Debug` output when no
  debugger listens (`DebugProvider.Unix.cs` and `DebugProvider.Windows.cs` of dotnet/runtime v10.0.0): `syslog` at
  `LOG_DEBUG` with a `"%s"` format (`debug_log_syslog.c`, or `debug_log_none.c`, which drops it, where the system has no
  `syslog`), and `OutputDebugStringW` on Windows. .NET's copy to stderr under `DOTNET_DebugWriteToStdErr` is not
  reproduced, since the runtime reads no environment variables; the 4091-character chunks of the Windows provider are
  left to the managed caller.

## 2. Findings

### [MEDIUM] Execution-lock hand-over is not FIFO; blocking waits must suspend the lock by hand
- Category: concurrency / design. Status: CONFIRMED by code.
- Where: `src/runtime/exec.c` (`iron_exec_yield_execution`, `iron_exec_suspend_execution`).
- Blocking internal calls give up the lock around their wait: `Thread.Sleep` (`threading.c`), `Join` (`exec.c`,
  `iron_thread_ctx_join`), the monitor waits (`monitor.c`) and console reads (`console.c`,
  `icall_ConsolePal_ReadBytes`). Each new blocking call (file reads, later P/Invoke) has to do the same.
- The hand-over itself (`exec.c`, `iron_exec_yield_execution`) is a plain mutex plus two atomic counters
  (`execution_waiters`, `execution_turns`): the yielding thread unlocks, then spins on `iron_thread_yield` until another
  thread has taken the lock or nobody waits. It is not FIFO: which waiter gets the lock is up to the mutex.
- Fix: see section 4 for the target design (a safepoint protocol instead of one lock).

### [HIGH] Threads are never reclaimed: zombie pthreads, leaked contexts, permanent GC roots
- Category: memory / resource leak, performance. Status: **CONFIRMED**.
- Where: `exec.c:1669-1721` (`managed_thread_entry` releases only the start delegate, parameter, exception, evaluation
  stack and frame memory at exit), `:1788-1808` (`iron_thread_destroy` is called only from `iron_exec_destroy` and one
  start failure path in `threading.c`), `gc.c:780-808` (every context ever created is a root for its `Thread`
  object). The native thread is joined only if managed code calls `Join`; it is never
  detached.
- Repro P12: 400 short threads that are never joined kill the process ("Execution error") under a 4 GB address-space
  limit; 200 succeed. A real `-m32` build with no limit dies the same way at 600.
- Repro P18b: 200 finished and joined threads each capturing 64 KiB leave 12.8 MiB reachable after
  `GC.GetTotalMemory(true)`; .NET reports 0.
- Also quadratic: `iron_exec_find_managed_thread` (`exec.c:1415-1435`) scans every context under a global lock on each
  `Start`, `Join` and `IsAlive`.
- Fix: at thread exit, under the lock, unregister the context, clear its roots and free the stacks. Detach the native
  thread and signal a per-thread "exited" event that `Join` waits on. Store the context pointer in a native-int field of
  the managed `Thread` and null it at exit.

### [HIGH] One OS thread per task, delay, cancellation timer and await continuation
- Category: performance / design / missing-feature. Status: **CONFIRMED**.
- Where: `corlib/System/Threading/Tasks/Task.cs:132` and `:459`,
  `corlib/System/Runtime/CompilerServices/AsyncContinuation.cs:40` and `:76`,
  `corlib/System/Threading/CancellationTokenSource.cs` (`CancelAfter`),
  `corlib/System/Threading/SynchronizationContext.cs:31`.
- Repro P13: 300 sequential `await Task.Delay(1)` take 1499 ms on x86-64 (about 5 ms each, at least two thread creations
  per await). Combined with the previous finding, 250 awaits **hang** under a 4 GB address-space limit and 300 hang in
  the `-m32` build: thread creation fails on a background thread and the task never completes.
- Fix: a runtime thread pool plus a timer queue (design in section 4). `Task.Run`, continuations and `Post` enqueue work
  items; `Task.Delay` and `CancelAfter` register timer nodes.

### [HIGH] Background threads block process exit forever; the exit code is lost
- Category: correctness. Status: **CONFIRMED**.
- Where: `corlib/System/Threading/Thread.cs:47` (`IsBackground` is a plain auto-property the runtime never sees),
  `exec.c:1797-1799` (at shutdown `iron_thread_destroy` joins every thread with an infinite timeout),
  `threading.c:257-261` (`Sleep(-1)` loops forever).
- Repro P4: a background thread looping on `Sleep(50)`, `Main` returns 7. .NET exits with 7; IronNet prints "main done"
  and hangs. Every corlib helper thread is marked background, so one pending `Task.Delay(-1, token)` or a blocked
  continuation hangs any program at exit.
- Fix: pass the flag to the native context. At shutdown wait only for foreground threads, then stop the world and exit
  without joining background ones.

### [MEDIUM] Some monitor and thread-API errors raise the wrong exception
- Category: correctness. Status: **CONFIRMED** by reading.
- `Monitor.Exit` without `Enter` raises `SynchronizationLockException`, and `Thread.Start` on a finished thread or
  `Join` on an unstarted one raises `ThreadStateException`, as .NET does. Still wrong, checked against .NET 10:
  - `Monitor.Enter(null)` and `GC.SuppressFinalize(null)` / `ReRegisterForFinalize(null)` raise
    `NullReferenceException` (.NET: `ArgumentNullException`, parameter `obj`).
  - `Thread.Sleep(-2)` raises `ArgumentException` (.NET: `ArgumentOutOfRangeException` for `millisecondsTimeout`);
    `Sleep(TimeSpan)` and `Join(TimeSpan)` do not check their range. The corlib's argument exceptions also lack
    `ParamName`, `ActualValue` and the .NET message format (`managed-corlib.md`).
  - `IRON_ERR_MUTEX_ERROR` becomes `SynchronizationLockException`, but mutex and condition-variable initialization
    failures return the same code (`src/platform/posix/thread.c`, `src/platform/windows/thread.c`).
  - `IRON_ERR_DEADLOCK` and `IRON_ERR_THREAD_JOIN` are not mapped and surface as `InvalidProgramException`.
- Fix: library checks in the corlib, and distinct error codes for initialization failures.

### [HIGH] Two threads joining the same thread: data race, then process death
- Category: concurrency. Status: **CONFIRMED**.
- Where: `exec.c:1753-1786` (`iron_thread_ctx_join`). `native_joined` is checked before the lock is suspended, so both
  joiners reach `iron_thread_join` on the same handle (`src/platform/posix/thread.c`). That is a double `pthread_join`,
  or an unmapped `IRON_ERR_THREAD_JOIN` for the loser.
- Repro P16: main plus two joiners on one target fails in 3/3 runs with "Execution error". TSan flags
  `src/platform/posix/thread.c`. Legal and common in .NET.
- `Join` also polls with `iron_thread_sleep(1)` (`exec.c:1770-1778`), so every join costs at least 1 ms.
- Fix: a per-thread exited event (mutex, condvar, flag); joiners wait on it with a monotonic timeout and never touch the
  native handle.

### [MEDIUM] Waiting for another thread's type initializer is a busy loop
- Category: performance (ECMA-335 I.8.9.5, II.10.5.3.3). Status: **CONFIRMED** by code reading.
- Where: `statics.c` (`iron_type_init_static`, `type_init_wait_would_deadlock`). The type records the thread running its
  initializer (`static_init_thread`). Another thread that reaches it waits until the initializer finishes, unless the
  waits-for chain (`iron_thread_context_t.waiting_for_type_init`) leads back to itself, in which case it proceeds as
  II.10.5.3.3 allows; the initializer's own thread sees the statics as they are. `examples/TypeInitWaitTest.cs` has the
  main thread and a worker read a static while its `.cctor` runs; both see the initialized value, as on .NET.
- The wait suspends the execution lock, calls `iron_thread_yield` and retries; there is no condition variable, so a
  waiting thread spins for the whole duration of the initializer.
- A failed initializer is latched: `iron_exec_wrap_type_initializer_failure` (`exec.c`) wraps the exception in a
  `TypeInitializationException` whose `TypeName` is the type's name as `Type.ToString` writes it
  (`iron_type_append_name`, ``List`1[System.Int32]``), the type keeps it in `static_init_exception` (a GC handle), and
  every later access, also by the threads that were waiting, rethrows that same object
  (`examples/TypeInitFailureTest.cs`).
- Fix: waiters parked on a condition variable (or the per-thread park object of section 4) instead of spinning.

### [HIGH] Finalizers run inline on the mutator that triggered the collection, mid-collection
- Category: gc-safety / concurrency. Status: **CONFIRMED** (re-entrancy), PLAUSIBLE (mid-collection lock release).
- Where: `gc.c:900-941` (`gc_run_finalizers`), called at `gc.c:970` between mark and sweep.
- Repro P17: main holds `lock (gate)` and sets `inCritical`; the finalizer takes `lock (gate)` and checks the flag.
  IronNet runs 200 of 200 finalizers inside the owner's critical section, because the monitor is re-entrant for the same
  thread. .NET: 0.
- A finalizer that blocks (`lock`, `Sleep`, `WaitOne`) calls `iron_exec_suspend_execution` while
  `collection_in_progress` is set. Other threads then run and allocate inside a half-finished collection, and their own
  collections are skipped. A finalizer that blocks forever disables GC for the rest of the process.
- Fix: a dedicated finalizer thread with a freachable queue. The collector only moves objects to the queue, and
  `GC.WaitForPendingFinalizers` (today a no-op, correct only because finalizers run inline) waits on it.

### [MEDIUM] Monitor.Wait returns true after a timeout; one Pulse can release several waiters
- Category: correctness. Status: **CONFIRMED**.
- Where: `monitor.c:232-253` (generation counter), `:287-290`.
- Any waiter that leaves `cond_wait` by timeout or spurious wakeup after some pulse sees a changed generation and
  reports itself signaled.
- Repro P3: two waiters with 1 s timeouts and one `Pulse`. .NET: one true, one false. IronNet (Linux and both wine
  builds): two true.
- ECMA's FIFO waiting queue to ready queue order is not implemented either.
- Fix: an intrusive FIFO of waiter nodes (one per waiting thread, with a `signaled` flag and that thread's own park
  condvar). `Pulse` pops one node, `PulseAll` drains the list, a timeout unlinks its own node.

### [MEDIUM] Monitor fast path is heavy and always drops the GIL
- Category: performance. Status: **CONFIRMED** by code and timing.
- Where: `monitor.c:34-76` (global `thread_lock` on every `Enter`, `Exit`, `Pulse` and `Wait` to find the sync block),
  `:78-81` and `:96` (a GC handle allocated and freed per `Enter`, although the arguments stay rooted on the evaluation
  stack during the call),
  `:104-112` (lock dropped and retaken even when uncontended, and for `TryEnter(obj, 0)`), `:10-18` (a mutex and two
  condvars per locked object, roughly 190 bytes plus malloc overhead on 64-bit glibc).
- Measured (Release, x86-64): an uncontended `lock {}` pair costs about 3.1 us against 0.22 us for the loop body alone.
  `Interlocked.Increment` costs about 1.3 us, almost all of it generic call dispatch (`iron_type_resolve_token`,
  `iron_assembly_find_type` and `strcmp` are about 35% of the profile). The lock primitive will become the bottleneck
  once call dispatch is fixed.
- Fix: thin locks (section 4).

### [MEDIUM] Timed waits use the wall clock
- Category: correctness / portability. Status: **PLAUSIBLE** (cannot step the clock here).
- Where: `src/platform/posix/thread.c` (`iron_cond_timedwait`) uses `CLOCK_REALTIME` with a default-attribute condvar.
  `monitor.c:182` and `:248` treat a FALSE return as a timeout without re-checking the monotonic deadline.
- Effect: a forward clock step (NTP, resume from suspend) makes `Monitor.Wait`, `TryEnter` and `WaitOne` time out early.
  A backward step extends them by the step size.
- Fix: `pthread_condattr_setclock(CLOCK_MONOTONIC)` where available; `pthread_cond_timedwait_relative_np` on macOS; in
  all callers loop until the monotonic deadline has actually passed.

### [MEDIUM] Atomics exist for GCC, Clang and MSVC only
- Category: portability. Status: **CONFIRMED** by reading.
- `cmake/IronPlatform.cmake` stops for any compiler other than GCC, Clang or MSVC, which rules out xlc on AIX and Sun
  cc. There is no lock-based fallback for 64-bit operations on targets that have neither native support nor libatomic
  (CMake probes for libatomic and links it when needed). The MSVC atomics are out-of-line calls to the Interlocked
  functions.
- Fix: an in-tree striped-lock fallback, backends for the other compilers, and inline MSVC intrinsics once an MSVC
  build is verified.

### [MEDIUM] `[ThreadStatic]` is not implemented
- Category: missing-feature / correctness. Status: **CONFIRMED**.
- There is no `ThreadStatic` string anywhere in `src/` or `corlib/`. Probe P6 (attribute declared in the probe): the
  worker sees main's value 99 and main then sees the worker's 5. .NET: 0 and 99.
- Binaries built against the reference assemblies silently share such fields.
- Fix: at static layout time put fields carrying `System.ThreadStaticAttribute` into a per-type thread-static block.
  Each thread context keeps a growable array indexed by a per-type slot id, lazily allocated, scanned as roots, freed at
  thread exit. `ThreadLocal<T>` and `AsyncLocal<T>` build on it.

### [MEDIUM] Environment members are stubs
- Category: correctness / missing-feature. Status: **CONFIRMED**.
- `:55`: `ExitCode` is never read by the host (`main.c:371-396`). Probe P20: `void Main` with `ExitCode = 3` exits 0.
- `:60`: `ProcessorCount => 1`. `:13`: `NewLine` is "\n" on Windows too. `:50`, `:65` and following: `CommandLine`,
  `MachineName`, `UserName`, `StackTrace` are constants.
- `environment.c:73-89`: `Exit` calls `exit()` directly, with no finalizers and no managed stream flush.
- Fix: add platform calls for cwd, environment variables, CPU count, host and user name; make the host honour
  `ExitCode`.

### [LOW] Cygwin is not a supported target
- Category: portability. Status: **PLAUSIBLE**.
- CMake treats Cygwin as POSIX (`UNIX`), which matches its pthread API, but nothing has been built there.

### [MEDIUM] Memory-model compliance is an accident of the GIL
- Category: correctness on weakly ordered CPUs / design. Status: **CONFIRMED** by code; it has no visible effect while
  the GIL exists.
- `volatile.` is honoured only for `cpblk` / `initblk` (`exec.c:3927`, `:3947`). For field and indirect loads and stores
  the flag is set at `:4471` and cleared at `:6387`, never read.
- All managed memory access is `memcpy` through `void *` (`exec.c`, `read_storage_element`, `store_field_value`). On
  strict-alignment CPUs (ARMv5, MIPS, SPARC) the compiler must emit byte-wise or paired partial loads for that. Without
  a GIL this breaks I.12.6.6 (atomic aligned native-size access) and can tear object references.
- There is no publication barrier for new objects: on ARM or POWER another core could see a reference before the
  header's `type` store.
- `Thread._nextId++` (`Thread.cs:15`, `:22`), `ctx->next_thread_id++` (`exec.c:1599`), the hashmaps, caches and the GC
  list are all unsynchronized.
- Action: record these as preconditions for removing the GIL (section 4). Nothing to fix while the GIL stays, apart from
  documenting it.

### [LOW] Dead, duplicated or misleading code in the area
- Category: design / docs. Status: **CONFIRMED** by grep.
- Unused fields: `thread->tls`, `wait_handle`, `sync_pool`, `ctx->current_thread`, the `WAITING` and `SUSPENDED`
  states.
- `exec.c:1403-1413` (`iron_exec_get_current_thread`) silently maps any unregistered native thread to the main thread's
  context. That is a trap for a future finalizer or pool thread; make it an error.

### [low] The native stack bound is known on Linux and macOS only
- Category: portability. Status: from reading.
- `iron_thread_get_stack_low_bound` returns a bound only on Linux, macOS and Windows; elsewhere deep recursion overflows
  the native stack and crashes instead of failing with "Stack overflow.".
- The limit is cached per thread context, so an embedder that calls in from a second native thread without its own
  context uses the main thread's limit.
- Under wine, `abort()` exits with code 3, not the code .NET uses for a fatal error on Windows.

## 3. Missing features against ECMA-335 and .NET Standard 2.0

**Thread**
- `IsBackground` and `Priority` have no effect; `ThreadState`, `Interrupt`, `Yield`, `SpinWait`, `MemoryBarrier`,
  `VolatileRead`/`VolatileWrite`, `IsThreadPoolThread`, `maxStackSize` constructors,
  `CurrentCulture`/`CurrentUICulture`, `ExecutionContext`, data slots, `Join(TimeSpan)`, apartment state,
  `ThreadInterruptedException`, `ThreadStartException`, `ThreadAbortException` are absent.
- Native thread name, CPU count and stack size are never applied.

**Monitor, Interlocked, Volatile**
- `Monitor.IsEntered`, `Wait(object, TimeSpan)`, `TryEnter(..., ref bool)` with timeouts, `lockTaken` validation.
- `Interlocked` for `float`, `double`, `IntPtr` and generic `T`.
- The whole `Volatile` class.
- `volatile.` and `unaligned.` prefixes on field and indirect access.

**Wait handles and primitives**
- `WaitHandle.WaitAny`, `WaitAll`, `SignalAndWait`, `SafeWaitHandle`, named handles, `AbandonedMutexException`,
  `SemaphoreFullException`.
- `SemaphoreSlim`, `ManualResetEventSlim`, `ReaderWriterLockSlim`, `CountdownEvent`, `Barrier`, `SpinLock`, `SpinWait`,
  `Lazy<T>`, `LazyInitializer`, `ThreadLocal<T>`, `AsyncLocal<T>`.

**Scheduling**
- `ThreadPool` (including `RegisterWaitForSingleObject`), `Timer`, `TaskScheduler`, `TaskFactory`, `ExecutionContext`
  flow.

**Runtime**
- Thread statics, safepoints and thread suspension, a finalizer thread and `GC.WaitForPendingFinalizers`,
  a `.cctor` wait that parks instead of spinning, unhandled-exception policy,
  the foreground/background exit rule.

**Platform**
- High-resolution monotonic clock (for `Stopwatch`, which is missing), UTC offset and time-zone query (the only
  local-time call returns "now"), CPU count, environment variables, cwd, host and user name, process id.
- File, directory, socket and poll abstractions (only stdio console and `fopen` in the PE loader exist).
- Dynamic library loading for P/Invoke, console control and signals (`CancelKeyPress`, SIGPIPE), guard-page or
  stack-limit query.

## 4. Redesign recommendations

**Keep**
- The build-selected OS and compiler backends and the `iron_mutex`, `iron_cond`, `iron_tls` and thread start/join
  wrappers.
- The byte-wise LE readers and the big-endian-aware `InitializeArray`.
- `Monitor`-based managed `EventWaitHandle` / `Semaphore` as an interim.

**Delete**
- The unused struct fields of the thread context.

**Rewrite**

1. **Execution model: an honest GIL first, then safepoints.**
   - Real parallelism is not reachable by tuning the current lock. The GC (global list, no allocation lock, inline
     finalizers), the type loader (lazy unsynchronized layout, bodies, vtables, statics) and every runtime hashmap
     assume a single mutator.
   - Stage A, now: a per-thread context pointer in `__thread` / `__declspec(thread)` with `pthread_getspecific` as
     fallback. The GIL becomes `{mutex, condvar, owner, waiters, volatile switch_request}`. Threads hold it across
     frames and poll `switch_request` at backward branches, calls, returns and allocation. Waiters set the flag after a
     2-5 ms timed wait. Handoff is direct, to the head of a FIFO.
   - Every blocking operation goes through one pair, `iron_thread_enter_blocking()` / `iron_thread_leave_blocking()`,
     which also records the thread as GC-safe.
   - Stage B: the same poll becomes a GC safepoint. Each thread has an atomic state `{MANAGED, SAFE, BLOCKED_FOR_GC}`.
     Stop-the-world sets a global flag and waits on a condvar until no thread is `MANAGED`. Nothing depends on signals
     or `SuspendThread`, so it ports to any pthreads or Win32 target.
   - Stage C, removing the GIL: per-thread allocation buffers, a loader lock with per-type init locks, lock-free read
     and locked write for resolved-token caches, a handle-table lock, and the memory-model work below. Until C is
     complete, describe the runtime as concurrent but not parallel.

2. **Atomics and memory model: `iron/atomic.h` of the compiler backend.**
   - Today: GCC/Clang inline `__atomic_*`; MSVC out-of-line Interlocked functions. To add: inline MSVC `_Interlocked*`
     intrinsics with `__iso_volatile_*` on ARM; xlc and Sun `<atomic.h>`; a striped-mutex fallback, also used for 64-bit
     operations on 32-bit targets without native support.
   - Explicit orders: `load_relaxed`, `load_acquire`, `store_release`, seq_cst CAS / exchange / add, and `fence`. Today
     every load and store is seq_cst; with MSVC a load is a locked `cmpxchg` write.
   - Mapping: `volatile.` load is acquire, `volatile.` store is release; `Interlocked` and `MemoryBarrier` are seq_cst;
     object allocation ends with a release fence before the reference can escape.
   - Aligned field and element access uses typed single-instruction loads and stores (`__builtin_assume_aligned` or a
     may-alias typedef). The `memcpy` path stays only behind `unaligned.` and packed layouts.

3. **Monitors: thin locks, then inflation.**
   - Merge `flags`, `mark` and the lock into one 32-bit header word: `[owner thread index:16 | recursion:6 | state:2 |
     gc/hash bits]`. Uncontended `Enter` and `Exit` are a load, compare and store under the GIL, and one CAS after it.
     No malloc, no global lock, no GC handle, no syscalls. `sync_block` leaves the header, saving 8 bytes per object.
   - Inflate on contention, `Wait`, or recursion overflow into a fat monitor taken from a chunked table (index stored in
     the lock word) and recycled by the sweep.
   - A fat monitor is `{owner, recursion, entry FIFO, wait FIFO}`. Blocking uses one park object per *thread* (mutex,
     condvar, flag; futex or `WaitOnAddress` where available) instead of two condvars per object.
   - The same park object implements `Join`, `Sleep` with `Interrupt`, `WaitAny`/`WaitAll` (one waiter node enqueued on
     several objects), and exact FIFO `Pulse`.

4. **Thread pool, timers and I/O for async.**
   - Workers created lazily, up to `ProcessorCount` (higher when workers block). Each owns a Chase-Lev deque; an
     intrusive global injection queue takes work from non-pool threads. Continuations queued from a worker go to its
     LIFO slot. Idle workers steal, spin briefly, then park.
   - Starvation rule: if the global queue has not drained for about 500 ms, add a worker. Hill climbing is optional
     later.
   - One timer queue (4-ary heap or hashed wheel) serviced by whichever thread is parked with the earliest deadline.
     `Task.Delay`, `CancelAfter` and `Timer` become heap nodes with no thread.
   - `iron_poller` (epoll, kqueue, IOCP, AIX pollset, `poll` fallback) shares that wait, so I/O completions and timers
     wake the same sleeper.
   - Managed work items are pooled, or the `Task` implements the work-item interface itself, so an `await` allocates no
     extra objects. Even under the GIL this removes the thread-per-await cost and the 32-bit exhaustion.

5. **Platform layer.**
   - A bare-metal port is one more OS backend directory (a no-threads thread backend) selected by
     `cmake/IronPlatform.cmake`.
   - Treat Cygwin as POSIX. Define `_DARWIN_C_SOURCE` and `__EXTENSIONS__` where needed instead of a blanket
     `_POSIX_C_SOURCE`.

## 5. Suggested order of work

1. Add a TSan job over the Task and Thread examples to CI.
2. `enter_blocking` / `leave_blocking` around console and file I/O, sleep and join; a FIFO hand-over of the GIL.
3. Thread lifecycle: unregister and detach at exit, per-thread exited event for `Join`, background flag at shutdown, the
   remaining error-to-exception mapping.
4. A parked wait for type initializers; a finalizer thread and
   `GC.WaitForPendingFinalizers`.
5. Monitor rewrite: per-thread park object, FIFO wait and entry queues (fixes the `Wait` return value), thin lock word,
   monotonic timed waits.
6. Runtime ThreadPool and timer queue; move `Task`, continuations, `Delay`, `CancelAfter` and `Post` onto them; then
   `Timer`, `SemaphoreSlim`, `ManualResetEventSlim`, `WaitAny`/`WaitAll`.
7. `[ThreadStatic]`, `ThreadLocal<T>`, `Volatile`, the remaining `Interlocked` overloads, `Thread.Yield` / `SpinWait` /
   `Interrupt`.
8. `iron/atomic.h` (inline, ordered, per-compiler, with fallback); macOS, Cygwin and old-Windows
   fixes; platform split; real `Environment` data; delete the dead code.
9. Safepoint-based stop-the-world (Stage B), then the audit of GC, loader and caches needed before the GIL can go
    (Stage C).
