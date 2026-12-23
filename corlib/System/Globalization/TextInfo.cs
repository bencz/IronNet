// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0,
// src/libraries/System.Private.CoreLib/src/System/Globalization/TextInfo.cs (adapted for IronNet: the invariant culture's
// data and the simple case mappings of globalization-invariant mode).

namespace System.Globalization
{
    public sealed class TextInfo : ICloneable
    {
        internal static readonly TextInfo Invariant = new TextInfo(true);

        private string _listSeparator;
        private bool _isReadOnly;

        private TextInfo(bool isReadOnly)
        {
            _isReadOnly = isReadOnly;
        }

        public int ANSICodePage => 1252;

        public int OEMCodePage => 437;

        public int MacCodePage => 10000;

        public int EBCDICCodePage => 37;

        public int LCID => CultureInfo.LOCALE_INVARIANT;

        public string CultureName => string.Empty;

        public bool IsReadOnly => _isReadOnly;

        public bool IsRightToLeft => false;

        public object Clone()
        {
            TextInfo clone = (TextInfo)MemberwiseClone();
            clone._isReadOnly = false;
            return clone;
        }

        public static TextInfo ReadOnly(TextInfo textInfo)
        {
            ArgumentNullException.ThrowIfNull(textInfo);
            if (textInfo.IsReadOnly)
            {
                return textInfo;
            }

            TextInfo clone = (TextInfo)textInfo.MemberwiseClone();
            clone._isReadOnly = true;
            return clone;
        }

        public string ListSeparator
        {
            get => _listSeparator ?? ",";
            set
            {
                ArgumentNullException.ThrowIfNull(value);
                if (_isReadOnly)
                {
                    throw new InvalidOperationException(SR.InvalidOperation_ReadOnly);
                }
                _listSeparator = value;
            }
        }

        public char ToLower(char c)
        {
            return CharUnicodeInfo.ToLower(c);
        }

        public string ToLower(string str)
        {
            ArgumentNullException.ThrowIfNull(str);
            return Ordinal.ToLower(str);
        }

        public char ToUpper(char c)
        {
            return CharUnicodeInfo.ToUpper(c);
        }

        public string ToUpper(string str)
        {
            ArgumentNullException.ThrowIfNull(str);
            return Ordinal.ToUpper(str);
        }

        public override bool Equals(object obj)
        {
            return obj is TextInfo;
        }

        public override int GetHashCode()
        {
            return CultureName.GetHashCode();
        }

        public override string ToString()
        {
            return "TextInfo - " + CultureName;
        }
    }
}
