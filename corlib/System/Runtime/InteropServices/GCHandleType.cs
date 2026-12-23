// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0,
// src/libraries/System.Private.CoreLib/src/System/Runtime/InteropServices/GCHandleType.cs

namespace System.Runtime.InteropServices
{
    // The values are mapped to the collector's handle types by src/corlib/marshal.c (g_gc_handle_types).
    public enum GCHandleType
    {
        Weak = 0,
        WeakTrackResurrection = 1,
        Normal = 2,
        Pinned = 3
    }
}
