// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/MissingMemberException.cs (adapted for IronNet).

namespace System
{
    public class MissingMemberException : MemberAccessException
    {
        public MissingMemberException()
            : base(SR.Arg_MissingMemberException)
        {
            HResult = HResults.COR_E_MISSINGMEMBER;
        }

        public MissingMemberException(string message)
            : base(message ?? SR.Arg_MissingMemberException)
        {
            HResult = HResults.COR_E_MISSINGMEMBER;
        }

        public MissingMemberException(string message, Exception inner)
            : base(message ?? SR.Arg_MissingMemberException, inner)
        {
            HResult = HResults.COR_E_MISSINGMEMBER;
        }

        public MissingMemberException(string className, string memberName)
        {
            ClassName = className;
            MemberName = memberName;
            HResult = HResults.COR_E_MISSINGMEMBER;
        }

        protected string ClassName;
        protected string MemberName;
        protected byte[] Signature;

        public override string Message => ClassName == null ? base.Message : SR.Format(SR.MissingMember_Name, ClassName, MemberName);
    }
}
