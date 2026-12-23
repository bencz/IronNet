// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0,
// src/libraries/System.Private.CoreLib/src/System/Globalization/CultureInfo.cs and CultureData.cs (adapted for IronNet:
// globalization-invariant mode with predefined cultures only, so the invariant culture is the only culture; the current
// cultures live in fields of the Thread instead of thread-static fields).

using System.Threading;

namespace System.Globalization
{
    public class CultureInfo : IFormatProvider, ICloneable
    {
        internal const int LOCALE_INVARIANT = 0x007F;
        private const string InvariantDisplayName = "Invariant Language (Invariant Country)";

        private static readonly CultureInfo s_InvariantCultureInfo = new CultureInfo(true, false);
        private static CultureInfo s_DefaultThreadCurrentCulture;
        private static CultureInfo s_DefaultThreadCurrentUICulture;

        // The current cultures flow with the ExecutionContext: setting one sets these AsyncLocal values, and their change
        // handlers keep the thread's fields, which the getters read, in step with the context the thread runs.
        private static AsyncLocal<CultureInfo> s_asyncLocalCurrentCulture;
        private static AsyncLocal<CultureInfo> s_asyncLocalCurrentUICulture;

        internal readonly bool _isInherited;
        private readonly bool _useUserOverride;
        private bool _isReadOnly;
        internal NumberFormatInfo _numInfo;
        private TextInfo _textInfo;

        public CultureInfo(string name)
            : this(name, true)
        {
        }

        public CultureInfo(string name, bool useUserOverride)
        {
            ArgumentNullException.ThrowIfNull(name);
            if (!IsInvariantName(name))
            {
                throw new CultureNotFoundException(nameof(name), name, SR.Argument_CultureNotSupportedInInvariantMode);
            }

            _useUserOverride = useUserOverride;
            _isInherited = GetType() != typeof(CultureInfo);
        }

        public CultureInfo(int culture)
            : this(culture, true)
        {
        }

        public CultureInfo(int culture, bool useUserOverride)
        {
            ArgumentOutOfRangeException.ThrowIfNegative(culture);
            if (culture != LOCALE_INVARIANT)
            {
                throw new CultureNotFoundException(nameof(culture), culture, SR.Argument_CultureNotSupportedInInvariantMode);
            }

            _useUserOverride = useUserOverride;
            _isInherited = GetType() != typeof(CultureInfo);
        }

        private CultureInfo(bool isReadOnly, bool useUserOverride)
        {
            _isReadOnly = isReadOnly;
            _useUserOverride = useUserOverride;
        }

        // The undetermined culture "und" resolves to the invariant culture, as in .NET.
        private static bool IsInvariantName(string name)
        {
            return name.Length == 0 || string.Equals(name, "und", StringComparison.OrdinalIgnoreCase);
        }

        public static CultureInfo InvariantCulture => s_InvariantCultureInfo;

        public static CultureInfo CurrentCulture
        {
            get => Thread.CurrentThread._currentCulture ?? s_DefaultThreadCurrentCulture ?? s_InvariantCultureInfo;
            set
            {
                ArgumentNullException.ThrowIfNull(value);
                if (s_asyncLocalCurrentCulture == null)
                {
                    Interlocked.CompareExchange(ref s_asyncLocalCurrentCulture, new AsyncLocal<CultureInfo>(AsyncLocalSetCurrentCulture), null);
                }
                s_asyncLocalCurrentCulture.Value = value;
            }
        }

        public static CultureInfo CurrentUICulture
        {
            get => Thread.CurrentThread._currentUICulture ?? s_DefaultThreadCurrentUICulture ?? s_InvariantCultureInfo;
            set
            {
                ArgumentNullException.ThrowIfNull(value);
                if (s_asyncLocalCurrentUICulture == null)
                {
                    Interlocked.CompareExchange(ref s_asyncLocalCurrentUICulture, new AsyncLocal<CultureInfo>(AsyncLocalSetCurrentUICulture), null);
                }
                s_asyncLocalCurrentUICulture.Value = value;
            }
        }

        private static void AsyncLocalSetCurrentCulture(AsyncLocalValueChangedArgs<CultureInfo> args)
        {
            Thread.CurrentThread._currentCulture = args.CurrentValue;
        }

        private static void AsyncLocalSetCurrentUICulture(AsyncLocalValueChangedArgs<CultureInfo> args)
        {
            Thread.CurrentThread._currentUICulture = args.CurrentValue;
        }

        public static CultureInfo InstalledUICulture => s_InvariantCultureInfo;

        public static CultureInfo DefaultThreadCurrentCulture
        {
            get => s_DefaultThreadCurrentCulture;
            set => s_DefaultThreadCurrentCulture = value;
        }

        public static CultureInfo DefaultThreadCurrentUICulture
        {
            get => s_DefaultThreadCurrentUICulture;
            set => s_DefaultThreadCurrentUICulture = value;
        }

        public static CultureInfo CreateSpecificCulture(string name)
        {
            return new CultureInfo(name);
        }

        public static CultureInfo GetCultureInfo(int culture)
        {
            if (culture <= 0)
            {
                throw new ArgumentOutOfRangeException(nameof(culture), SR.ArgumentOutOfRange_NeedPosNum);
            }
            if (culture != LOCALE_INVARIANT)
            {
                throw new CultureNotFoundException(nameof(culture), culture, SR.Argument_CultureNotSupportedInInvariantMode);
            }
            return s_InvariantCultureInfo;
        }

        public static CultureInfo GetCultureInfo(string name)
        {
            ArgumentNullException.ThrowIfNull(name);
            if (!IsInvariantName(name))
            {
                throw new CultureNotFoundException(nameof(name), name, SR.Argument_CultureNotSupportedInInvariantMode);
            }
            return s_InvariantCultureInfo;
        }

        public static CultureInfo GetCultureInfo(string name, string altName)
        {
            ArgumentNullException.ThrowIfNull(name);
            ArgumentNullException.ThrowIfNull(altName);
            return GetCultureInfo(name);
        }

        public static CultureInfo GetCultureInfoByIetfLanguageTag(string name)
        {
            return GetCultureInfo(name);
        }

        public virtual CultureInfo Parent => s_InvariantCultureInfo;

        public virtual int LCID => LOCALE_INVARIANT;

        public virtual string Name => string.Empty;

        public string IetfLanguageTag => string.Empty;

        public virtual string DisplayName => InvariantDisplayName;

        public virtual string NativeName => InvariantDisplayName;

        public virtual string EnglishName => InvariantDisplayName;

        public virtual string TwoLetterISOLanguageName => "iv";

        public virtual string ThreeLetterISOLanguageName => "ivl";

        public virtual string ThreeLetterWindowsLanguageName => "IVL";

        public virtual CompareInfo CompareInfo => CompareInfo.Invariant;

        public virtual TextInfo TextInfo
        {
            get
            {
                if (_textInfo == null)
                {
                    TextInfo textInfo = _isReadOnly ? TextInfo.Invariant : (TextInfo)TextInfo.Invariant.Clone();
                    _textInfo = textInfo;
                }
                return _textInfo;
            }
        }

        public virtual bool IsNeutralCulture => false;

        public bool UseUserOverride => _useUserOverride;

        public bool IsReadOnly => _isReadOnly;

        public virtual NumberFormatInfo NumberFormat
        {
            get
            {
                if (_numInfo == null)
                {
                    NumberFormatInfo info = new NumberFormatInfo();
                    info._isReadOnly = _isReadOnly;
                    _numInfo = info;
                }
                return _numInfo;
            }
            set
            {
                ArgumentNullException.ThrowIfNull(value);
                VerifyWritable();
                _numInfo = value;
            }
        }

        public CultureInfo GetConsoleFallbackUICulture()
        {
            return this;
        }

        public void ClearCachedData()
        {
        }

        public virtual object GetFormat(Type formatType)
        {
            if (formatType == typeof(NumberFormatInfo))
            {
                return NumberFormat;
            }
            if (formatType == typeof(DateTimeFormatInfo))
            {
                return DateTimeFormatInfo.InvariantInfo;
            }
            return null;
        }

        public virtual object Clone()
        {
            CultureInfo clone = (CultureInfo)MemberwiseClone();
            clone._isReadOnly = false;
            if (_numInfo != null)
            {
                clone._numInfo = (NumberFormatInfo)_numInfo.Clone();
            }
            if (_textInfo != null)
            {
                clone._textInfo = (TextInfo)_textInfo.Clone();
            }
            return clone;
        }

        public static CultureInfo ReadOnly(CultureInfo ci)
        {
            ArgumentNullException.ThrowIfNull(ci);
            if (ci.IsReadOnly)
            {
                return ci;
            }

            CultureInfo newInfo = (CultureInfo)ci.MemberwiseClone();
            if (ci._numInfo != null)
            {
                newInfo._numInfo = NumberFormatInfo.ReadOnly(ci._numInfo);
            }
            if (ci._textInfo != null)
            {
                newInfo._textInfo = TextInfo.ReadOnly(ci._textInfo);
            }
            newInfo._isReadOnly = true;
            return newInfo;
        }

        private void VerifyWritable()
        {
            if (_isReadOnly)
            {
                throw new InvalidOperationException(SR.InvalidOperation_ReadOnly);
            }
        }

        public override bool Equals(object value)
        {
            if (ReferenceEquals(this, value))
            {
                return true;
            }
            return value is CultureInfo that && Name.Equals(that.Name) && CompareInfo.Equals(that.CompareInfo);
        }

        public override int GetHashCode()
        {
            return Name.GetHashCode() + CompareInfo.GetHashCode();
        }

        public override string ToString()
        {
            return Name;
        }
    }
}
