// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/CharEnumerator.cs.

using System.Collections;
using System.Collections.Generic;

namespace System
{
    public sealed class CharEnumerator : IEnumerator, IEnumerator<char>, IDisposable, ICloneable
    {
        private string _str;
        private int _index = -1;

        internal CharEnumerator(string str)
        {
            _str = str;
        }

        public object Clone()
        {
            return MemberwiseClone();
        }

        public bool MoveNext()
        {
            int index = _index + 1;
            int length = _str.Length;

            if (index < length)
            {
                _index = index;
                return true;
            }

            _index = length;
            return false;
        }

        public void Dispose()
        {
            _str = null;
        }

        object IEnumerator.Current => Current;

        public char Current
        {
            get
            {
                int index = _index;
                string s = _str;
                if ((uint)index >= (uint)s.Length)
                {
                    throw new InvalidOperationException(index < 0 ? SR.InvalidOperation_EnumNotStarted : SR.InvalidOperation_EnumEnded);
                }

                return s[index];
            }
        }

        public void Reset()
        {
            _index = -1;
        }
    }
}
