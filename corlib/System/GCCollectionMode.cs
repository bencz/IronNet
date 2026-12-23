// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/coreclr/System.Private.CoreLib/src/System/GC.CoreCLR.cs

namespace System
{
    public enum GCCollectionMode
    {
        Default = 0,

        Forced = 1,

        Optimized = 2,

        Aggressive = 3,
    }
}
