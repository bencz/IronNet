// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/ObjectDisposedException.cs (adapted for IronNet).

namespace System
{
    public class ObjectDisposedException : InvalidOperationException
    {
        private readonly string _objectName;

        public ObjectDisposedException(string objectName)
            : this(objectName, SR.ObjectDisposed_Generic)
        {
        }

        public ObjectDisposedException(string objectName, string message)
            : base(message ?? SR.ObjectDisposed_Generic)
        {
            HResult = HResults.COR_E_OBJECTDISPOSED;
            _objectName = objectName;
        }

        public ObjectDisposedException(string message, Exception innerException)
            : base(message ?? SR.ObjectDisposed_Generic, innerException)
        {
            HResult = HResults.COR_E_OBJECTDISPOSED;
        }

        public override string Message
        {
            get
            {
                string name = ObjectName;
                if (string.IsNullOrEmpty(name))
                {
                    return base.Message;
                }

                string objectDisposed = SR.Format(SR.ObjectDisposed_ObjectName_Name, name);
                return base.Message + Environment.NewLine + objectDisposed;
            }
        }

        public string ObjectName => _objectName ?? string.Empty;
    }
}
