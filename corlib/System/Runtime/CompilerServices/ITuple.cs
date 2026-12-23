// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Runtime/CompilerServices/ITuple.cs

namespace System.Runtime.CompilerServices
{
    // Public since .NET Core 2.0; internal here because the netstandard2.0 contract does not have it.
    internal interface ITuple
    {
        int Length { get; }

        object this[int index] { get; }
    }
}
