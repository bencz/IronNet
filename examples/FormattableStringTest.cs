using System;
using System.Globalization;
using System.Runtime.CompilerServices;

// FormattableString and FormattableStringFactory: interpolated strings converted to FormattableString or IFormattable,
// the members of the created instance, formatting with providers and custom formatters, a user-defined subclass and
// the argument errors.
class FormattableStringTest
{
    sealed class Bracketing : IFormatProvider, ICustomFormatter
    {
        public object GetFormat(Type formatType)
        {
            return formatType == typeof(ICustomFormatter) ? this : null;
        }

        public string Format(string format, object arg, IFormatProvider formatProvider)
        {
            return "[" + (format ?? "-") + ":" + arg + "]";
        }
    }

    sealed class Fixed : FormattableString
    {
        public override string Format => "fixed {0}";
        public override int ArgumentCount => 1;

        public override object GetArgument(int index)
        {
            return "arg" + index;
        }

        public override object[] GetArguments()
        {
            return new object[] { GetArgument(0) };
        }

        public override string ToString(IFormatProvider formatProvider)
        {
            return "Fixed(" + (formatProvider == null ? "null" : formatProvider.GetType().Name) + ")";
        }
    }

    static void Describe(string name, FormattableString value)
    {
        Console.WriteLine(name + ": Format=\"" + value.Format + "\" ArgumentCount=" + value.ArgumentCount + " GetArguments().Length=" + value.GetArguments().Length);
        for (int i = 0; i < value.ArgumentCount; i++)
        {
            object argument = value.GetArgument(i);
            Console.WriteLine("  argument " + i + ": " + (argument == null ? "null" : argument.GetType().Name + " " + argument));
        }
        Console.WriteLine("  ToString(): " + value.ToString());
        Console.WriteLine("  Invariant: " + FormattableString.Invariant(value));
        Console.WriteLine("  CurrentCulture: " + FormattableString.CurrentCulture(value));
    }

    static void Expect(string name, Action action)
    {
        try
        {
            action();
            Console.WriteLine(name + ": no exception");
        }
        catch (ArgumentException exception)
        {
            Console.WriteLine(name + ": " + exception.GetType().Name + " " + exception.ParamName);
        }
        catch (Exception exception)
        {
            Console.WriteLine(name + ": " + exception.GetType().Name + " " + exception.Message);
        }
    }

    static void Main()
    {
        int count = 42;
        double ratio = 3.14159;
        string name = "Ada";
        object nothing = null;
        DateTime day = new DateTime(2024, 2, 29, 13, 45, 0);

        FormattableString basic = $"{name} has {count} items, ratio {ratio:F2}, {{braces}} [{count,6}] [{name,-5}] {nothing}";
        Describe("basic", basic);

        FormattableString plain = $"no holes {{here}}";
        Describe("plain", plain);

        FormattableString dated = $"{day:yyyy-MM-dd HH:mm} {count:X4} {ratio:E3} {-0.5:P1}";
        Describe("dated", dated);

        NumberFormatInfo comma = new NumberFormatInfo();
        comma.NumberDecimalSeparator = ",";
        comma.NegativeSign = "~";
        FormattableString numbers = $"{ratio:F3} {-ratio:N2} {count}";
        Console.WriteLine("comma provider: " + numbers.ToString(comma));
        Console.WriteLine("null provider: " + numbers.ToString(null));
        Console.WriteLine("custom formatter: " + basic.ToString(new Bracketing()));

        IFormattable formattable = $"{ratio:F1} and {count}";
        Console.WriteLine("IFormattable type is FormattableString: " + (formattable is FormattableString));
        Console.WriteLine("IFormattable ignores format: " + formattable.ToString("ignored", comma));
        Console.WriteLine("IFormattable null format: " + formattable.ToString(null, null));

        FormattableString created = FormattableStringFactory.Create("{0}-{1:D3}-{2}", "a", 7, null);
        Describe("created", created);
        object[] arguments = new object[] { 1, 2 };
        FormattableString shared = FormattableStringFactory.Create("{0}+{1}", arguments);
        Console.WriteLine("arguments array shared: " + ReferenceEquals(arguments, shared.GetArguments()));
        arguments[1] = 40;
        Console.WriteLine("after changing the array: " + shared);
        Console.WriteLine("empty arguments: " + FormattableStringFactory.Create("text only").ToString());

        Fixed custom = new Fixed();
        Describe("custom", custom);
        Console.WriteLine("custom as IFormattable: " + ((IFormattable)custom).ToString("x", CultureInfo.InvariantCulture));
        Console.WriteLine("custom in string.Format: " + string.Format("<{0}>", custom));

        Expect("Create(null format)", () => FormattableStringFactory.Create(null, 1));
        Expect("Create(null arguments)", () => FormattableStringFactory.Create("x", (object[])null));
        Expect("Invariant(null)", () => FormattableString.Invariant(null));
        Expect("CurrentCulture(null)", () => FormattableString.CurrentCulture(null));
        Expect("GetArgument(5)", () => created.GetArgument(5));
        Expect("GetArgument(-1)", () => created.GetArgument(-1));
        Expect("missing argument", () => FormattableStringFactory.Create("{0} {3}", 1).ToString());
        Expect("bad format", () => FormattableStringFactory.Create("{0", 1).ToString());
    }
}
