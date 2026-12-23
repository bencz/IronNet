using System;
using System.Globalization;

// The invariant culture and the culture-independent parts of System.Globalization against .NET: its identity, the
// number format data, read-only rules, invariant casing and ordinal comparisons.
class CultureInfoTest
{
    static void Main()
    {
        CultureInfo invariant = CultureInfo.InvariantCulture;
        Console.WriteLine("[" + invariant.Name + "] [" + invariant.DisplayName + "] [" + invariant.EnglishName + "] [" + invariant.NativeName + "]");
        Console.WriteLine(invariant.LCID + " " + invariant.TwoLetterISOLanguageName + " " + invariant.ThreeLetterISOLanguageName + " " +
                          invariant.ThreeLetterWindowsLanguageName + " " + invariant.IsNeutralCulture + " " + invariant.IsReadOnly + " " +
                          invariant.UseUserOverride + " [" + invariant.Parent.Name + "] " + (invariant.Parent == invariant) + " [" + invariant + "]");
        Console.WriteLine(CultureInfo.GetCultureInfo("").Equals(invariant) + " " + new CultureInfo("").IsReadOnly + " " + new CultureInfo("").Equals(invariant));

        NumberFormatInfo nfi = invariant.NumberFormat;
        Console.WriteLine(nfi.IsReadOnly + " [" + nfi.NegativeSign + "] [" + nfi.PositiveSign + "] [" + nfi.NumberDecimalSeparator + "] [" +
                          nfi.NumberGroupSeparator + "] " + nfi.NumberDecimalDigits + " [" + nfi.CurrencySymbol + "] [" + nfi.NaNSymbol + "] [" +
                          nfi.PositiveInfinitySymbol + "] [" + nfi.NegativeInfinitySymbol + "] [" + nfi.PercentSymbol + "] " + nfi.CurrencyNegativePattern + " " +
                          nfi.NumberNegativePattern + " " + nfi.PercentPositivePattern + " " + string.Join(",", nfi.NumberGroupSizes));
        try
        {
            nfi.NegativeSign = "~";
        }
        catch (InvalidOperationException e)
        {
            Console.WriteLine(e.Message);
        }

        NumberFormatInfo custom = (NumberFormatInfo)nfi.Clone();
        custom.NegativeSign = "~";
        custom.NumberDecimalSeparator = ",";
        custom.NumberGroupSeparator = ".";
        Console.WriteLine(custom.IsReadOnly + " " + (-1234.5).ToString("N2", custom) + " " + (-42).ToString(custom) + " " + double.Parse("~1.234,5", NumberStyles.Number, custom).ToString(invariant));
        Console.WriteLine(NumberFormatInfo.ReadOnly(custom).IsReadOnly + " " + NumberFormatInfo.InvariantInfo.IsReadOnly);

        try
        {
            custom.NumberDecimalDigits = 100;
        }
        catch (ArgumentOutOfRangeException e)
        {
            Console.WriteLine(e.Message);
        }

        TextInfo text = invariant.TextInfo;
        Console.WriteLine(text.ToUpper("straße é") + " " + text.ToLower("ÉCOLE") + " " + text.ToUpper('ÿ') + " " + text.ListSeparator + " " + text.IsReadOnly);

        CompareInfo compare = invariant.CompareInfo;
        Console.WriteLine(compare.Compare("abc", "abd", CompareOptions.Ordinal) + " " + compare.Compare("ABC", "abc", CompareOptions.OrdinalIgnoreCase) + " " +
                          compare.IndexOf("Hello", "LL", CompareOptions.OrdinalIgnoreCase) + " " + compare.IsPrefix("Hello", "he", CompareOptions.OrdinalIgnoreCase) + " " +
                          compare.IsSuffix("Hello", "lo", CompareOptions.Ordinal) + " " + compare.LastIndexOf("abcabc", "bc", CompareOptions.Ordinal));
        try
        {
            compare.Compare("a", "b", CompareOptions.Ordinal | CompareOptions.IgnoreCase);
        }
        catch (ArgumentException e)
        {
            Console.WriteLine(e.Message);
        }

        Console.WriteLine(StringComparer.OrdinalIgnoreCase.Equals("TEST", "test") + " " + StringComparer.Ordinal.Compare("a", "b") + " " +
                          (StringComparer.OrdinalIgnoreCase.GetHashCode("Key") == StringComparer.OrdinalIgnoreCase.GetHashCode("KEY")) + " " +
                          StringComparer.InvariantCulture.Equals(StringComparer.InvariantCulture) + " " + StringComparer.FromComparison(StringComparison.Ordinal).Equals("x", "x"));

        CultureInfo saved = CultureInfo.CurrentCulture;
        CultureInfo.CurrentCulture = invariant;
        Console.WriteLine(CultureInfo.CurrentCulture.Name.Length + " " + (1.5).ToString());
        CultureInfo.CurrentCulture = saved;
    }
}
