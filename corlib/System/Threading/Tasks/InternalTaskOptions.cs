// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Threading/Tasks/Task.cs (InternalTaskOptions)

namespace System.Threading.Tasks
{
    // The options a task keeps beside its TaskCreationOptions, in the same bits of its state (Task.OptionsMask).
    [Flags]
    internal enum InternalTaskOptions
    {
        None,
        InternalOptionsMask = 0x0000FF00,
        ContinuationTask = 0x0200,
        PromiseTask = 0x0400,
        HiddenState = 0x0800,
        LazyCancellation = 0x1000,
        QueuedByRuntime = 0x2000,
        DoNotDispose = 0x4000
    }
}
