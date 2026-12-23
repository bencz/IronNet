// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Exception.cs
// (adapted for IronNet: no serialization, no stack trace capture).

using System.Collections;

namespace System
{
    public class Exception
    {
        internal const string InnerExceptionPrefix = " ---> ";

        // The runtime reads _message by name when it raises an exception whose type has no (string message)
        // constructor (src/runtime/exec.c, create_managed_exception).
        internal string _message;
        private Exception _innerException;
        private IDictionary _data;
        private string _helpURL;
        private int _HResult;

        public Exception()
        {
            _HResult = HResults.COR_E_EXCEPTION;
        }

        public Exception(string message)
            : this()
        {
            _message = message;
        }

        public Exception(string message, Exception innerException)
            : this()
        {
            _message = message;
            _innerException = innerException;
        }

        public virtual string Message => _message ?? SR.Format(SR.Exception_WasThrown, GetClassName());

        public virtual IDictionary Data => _data ?? (_data = new ListDictionaryInternal());

        public Exception InnerException => _innerException;

        public virtual string HelpLink
        {
            get => _helpURL;
            set => _helpURL = value;
        }

        public int HResult
        {
            get => _HResult;
            set => _HResult = value;
        }

        // Null until the runtime records stack traces (docs/review/managed-corlib.md, "Exceptions have no stack traces").
        public virtual string StackTrace => null;

        private string GetClassName()
        {
            return GetType().ToString();
        }

        public new Type GetType()
        {
            return base.GetType();
        }

        public virtual Exception GetBaseException()
        {
            Exception inner = InnerException;
            Exception back = this;

            while (inner != null)
            {
                back = inner;
                inner = inner.InnerException;
            }

            return back;
        }

        public override string ToString()
        {
            string className = GetClassName();
            string message = Message;
            string stackTrace = StackTrace;
            string result = className;

            if (!string.IsNullOrEmpty(message))
            {
                result = string.Concat(result, ": ", message);
            }
            if (_innerException != null)
            {
                result = string.Concat(result, Environment.NewLine, InnerExceptionPrefix, _innerException.ToString(), Environment.NewLine,
                                       "   " + SR.Exception_EndOfInnerExceptionStack);
            }
            if (stackTrace != null)
            {
                result = string.Concat(result, Environment.NewLine, stackTrace);
            }

            return result;
        }
    }
}
