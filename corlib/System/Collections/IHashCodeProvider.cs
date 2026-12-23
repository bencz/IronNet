// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Collections/IHashCodeProvider.cs

using System.Runtime.CompilerServices;

namespace System.Collections
{
    public interface IHashCodeProvider
    {
        int GetHashCode(object obj);
    }
}
