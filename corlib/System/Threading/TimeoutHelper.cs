// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Threading/TimeoutHelper.cs

namespace System.Threading
{
    internal static class TimeoutHelper
    {
        // The remaining part of a finite timeout that started at startTime (Environment.TickCount64), 0 once it elapsed.
        public static long UpdateTimeOut(long startTime, long originalWaitMillisecondsTimeout)
        {
            ulong elapsedMilliseconds = (ulong)(Environment.TickCount64 - startTime);

            if (elapsedMilliseconds > long.MaxValue)
            {
                return 0;
            }

            long currentWaitTimeout = originalWaitMillisecondsTimeout - (long)elapsedMilliseconds;
            if (currentWaitTimeout <= 0)
            {
                return 0;
            }

            return currentWaitTimeout;
        }
    }
}
