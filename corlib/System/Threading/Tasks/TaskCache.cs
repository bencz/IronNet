// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Threading/Tasks/TaskCache.cs
// (adapted for IronNet: the choice of Task.FromResult (Task.cs) between a cached and a new task is made once per result
// type, through a delegate, instead of the pointer casts of .NET; the default value of a value type other than bool and
// int gets a new task).

namespace System.Threading.Tasks
{
    internal static class TaskCache
    {
        internal static readonly Task<bool> s_trueTask = CreateCacheableTask(true);
        internal static readonly Task<bool> s_falseTask = CreateCacheableTask(false);
        internal static readonly Task<int>[] s_int32Tasks = CreateInt32Tasks();

        // The cached Task<int> results are the values in [InclusiveInt32Min, ExclusiveInt32Max).
        internal const int InclusiveInt32Min = -1;
        internal const int ExclusiveInt32Max = 9;

        internal static Task<TResult> CreateCacheableTask<TResult>(TResult result)
        {
            return new Task<TResult>(false, result, (TaskCreationOptions)InternalTaskOptions.DoNotDispose, default(CancellationToken));
        }

        private static Task<int>[] CreateInt32Tasks()
        {
            Task<int>[] tasks = new Task<int>[ExclusiveInt32Max - InclusiveInt32Min];
            for (int i = 0; i < tasks.Length; i++)
            {
                tasks[i] = CreateCacheableTask(i + InclusiveInt32Min);
            }

            return tasks;
        }

        internal static Task<bool> FromBoolean(bool result)
        {
            return result ? s_trueTask : s_falseTask;
        }

        internal static Task<int> FromInt32(int result)
        {
            if ((uint)(result - InclusiveInt32Min) < (uint)(ExclusiveInt32Max - InclusiveInt32Min))
            {
                return s_int32Tasks[result - InclusiveInt32Min];
            }

            return new Task<int>(result);
        }

        internal static Task<VoidTaskResult> FromVoid(VoidTaskResult result)
        {
            return (Task<VoidTaskResult>)Task.CompletedTask;
        }
    }

    // Task.FromResult for one result type.
    internal static class TaskCache<TResult>
    {
        private static readonly Task<TResult> s_defaultResultTask = TaskCache.CreateCacheableTask(default(TResult));
        private static readonly Func<TResult, Task<TResult>> s_fromResult = CreateFromResult();

        internal static Task<TResult> FromResult(TResult result)
        {
            return s_fromResult(result);
        }

        private static Func<TResult, Task<TResult>> CreateFromResult()
        {
            if (typeof(TResult) == typeof(bool))
            {
                return (Func<TResult, Task<TResult>>)(object)new Func<bool, Task<bool>>(TaskCache.FromBoolean);
            }
            if (typeof(TResult) == typeof(int))
            {
                return (Func<TResult, Task<TResult>>)(object)new Func<int, Task<int>>(TaskCache.FromInt32);
            }
            if (typeof(TResult) == typeof(VoidTaskResult))
            {
                return (Func<TResult, Task<TResult>>)(object)new Func<VoidTaskResult, Task<VoidTaskResult>>(TaskCache.FromVoid);
            }
            if (typeof(TResult).IsValueType)
            {
                return FromValue;
            }

            return FromReference;
        }

        // The null of a reference type gets the cached task; boxing a reference is the identity, so this allocates nothing.
        private static Task<TResult> FromReference(TResult result)
        {
            return (object)result == null ? s_defaultResultTask : new Task<TResult>(result);
        }

        private static Task<TResult> FromValue(TResult result)
        {
            return new Task<TResult>(result);
        }
    }
}
