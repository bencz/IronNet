// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/MulticastDelegate.cs
// and the combination rules of src/coreclr/System.Private.CoreLib/src/System/MulticastDelegate.CoreCLR.cs (adapted for
// IronNet: the invocation list is a plain array of single-target delegates).

namespace System
{
    public abstract class MulticastDelegate : Delegate
    {
        // The single-target delegates the runtime invokes in order (src/runtime/exec.c); null for a single target. A
        // combined delegate always has two entries or more.
        private Delegate[] _invocationList;

        protected MulticastDelegate(object target, string method)
            : base(target, method)
        {
        }

        protected MulticastDelegate(Type target, string method)
            : base(target, method)
        {
        }

        private Delegate[] InvocationList => _invocationList ?? new Delegate[] { this };

        // A delegate of this type whose invocation list is list[0, count).
        private Delegate FromList(Delegate[] list, int count)
        {
            if (count == 0)
            {
                return null;
            }
            if (count == 1)
            {
                return list[0];
            }

            Delegate[] invocationList = new Delegate[count];
            Array.Copy(list, invocationList, count);
            MulticastDelegate result = (MulticastDelegate)MemberwiseClone();
            result._invocationList = invocationList;
            return result;
        }

        protected sealed override Delegate CombineImpl(Delegate follow)
        {
            if (follow is null)
            {
                return this;
            }

            if (follow.GetType() != GetType())
            {
                throw new ArgumentException(SR.Arg_DlgtTypeMis);
            }

            Delegate[] thisList = InvocationList;
            Delegate[] followList = ((MulticastDelegate)follow).InvocationList;
            Delegate[] list = new Delegate[thisList.Length + followList.Length];
            Array.Copy(thisList, list, thisList.Length);
            Array.Copy(followList, 0, list, thisList.Length, followList.Length);
            return FromList(list, list.Length);
        }

        // Removes the last occurrence of value's invocation list as a contiguous part of this one.
        protected sealed override Delegate RemoveImpl(Delegate value)
        {
            Delegate[] list = InvocationList;
            Delegate[] removed = ((MulticastDelegate)value).InvocationList;

            for (int start = list.Length - removed.Length; start >= 0; start--)
            {
                bool match = true;
                for (int i = 0; i < removed.Length && match; i++)
                {
                    match = list[start + i].Equals(removed[i]);
                }

                if (match)
                {
                    Delegate[] remaining = new Delegate[list.Length - removed.Length];
                    Array.Copy(list, remaining, start);
                    Array.Copy(list, start + removed.Length, remaining, start, list.Length - start - removed.Length);
                    return FromList(remaining, remaining.Length);
                }
            }

            return this;
        }

        public sealed override Delegate[] GetInvocationList()
        {
            Delegate[] list = InvocationList;
            return _invocationList == null ? list : (Delegate[])list.Clone();
        }

        protected override System.Reflection.MethodInfo GetMethodImpl()
        {
            return _invocationList == null ? base.GetMethodImpl() : _invocationList[_invocationList.Length - 1].Method;
        }

        public sealed override bool Equals(object obj)
        {
            if (obj == null || obj.GetType() != GetType())
            {
                return false;
            }

            MulticastDelegate other = (MulticastDelegate)obj;
            if (_invocationList == null && other._invocationList == null)
            {
                return base.Equals(obj);
            }

            Delegate[] list = InvocationList;
            Delegate[] otherList = other.InvocationList;
            if (list.Length != otherList.Length)
            {
                return false;
            }

            for (int i = 0; i < list.Length; i++)
            {
                if (!list[i].Equals(otherList[i]))
                {
                    return false;
                }
            }

            return true;
        }

        public sealed override int GetHashCode()
        {
            if (_invocationList == null)
            {
                return base.GetHashCode();
            }

            int hash = 0;
            for (int i = 0; i < _invocationList.Length; i++)
            {
                hash = hash * 33 + _invocationList[i].GetHashCode();
            }
            return hash;
        }

        public static bool operator ==(MulticastDelegate d1, MulticastDelegate d2)
        {
            if (d2 is null)
            {
                return d1 is null;
            }

            return ReferenceEquals(d2, d1) || d2.Equals(d1);
        }

        public static bool operator !=(MulticastDelegate d1, MulticastDelegate d2)
        {
            if (d2 is null)
            {
                return d1 is not null;
            }

            return !ReferenceEquals(d2, d1) && !d2.Equals(d1);
        }
    }
}
