using System;
using System.Globalization;
using System.Reflection;
using System.Threading;

// Members of the .NET Standard contract against .NET: the equality operators of the reflection types, the implicit
// conversion of DateTime to DateTimeOffset, unary plus on TimeSpan, DateTime.IsDaylightSavingTime of a UTC time and
// Thread.CurrentCulture and CurrentUICulture (on the current thread and on an unstarted or finished one).
class ContractOperatorsTest
{
    class Sample
    {
        public int Field;
        public int Property { get; set; }
        public event EventHandler Changed;
        public Sample() { }
        public Sample(int value) { Field = value; }
        public void Method() { }
        public virtual void Virtual() { }
        public void Raise() { Changed?.Invoke(this, EventArgs.Empty); }
    }

    static void Main()
    {
        Type type = typeof(Sample);
        Console.WriteLine((type.GetMethod("Method") == type.GetMethod("Method")) + " " + (type.GetMethod("Method") != type.GetMethod("Method")) + " " +
                          (type.GetMethod("Method") == type.GetMethod("Virtual")) + " " + (type.GetField("Field") == type.GetField("Field")) + " " +
                          (type.GetProperty("Property") == type.GetProperty("Property")) + " " + (type.GetEvent("Changed") == type.GetEvent("Changed")) + " " +
                          (type.GetConstructor(Type.EmptyTypes) == type.GetConstructor(Type.EmptyTypes)) + " " +
                          (type.GetConstructor(Type.EmptyTypes) != type.GetConstructor(new[] { typeof(int) })));

        MemberInfo member1 = type.GetMethod("Method");
        MemberInfo member2 = type.GetMethod("Method");
        MethodBase method = type.GetMethod("Method");
        MethodBase constructor = type.GetConstructor(Type.EmptyTypes);
        Console.WriteLine((member1 == member2) + " " + (method == constructor) + " " + (member1 == null) + " " + ((MemberInfo)null == null) + " " + (null == member1) + " " +
                          member1.Equals(member2) + " " + (member1.GetHashCode() == member2.GetHashCode()) + " " + (member1 == type.GetField("Field")));
        Console.WriteLine((type.GetMethod("Method") == (MethodInfo)null) + " " + ((FieldInfo)null != type.GetField("Field")) + " " + ((PropertyInfo)null == (PropertyInfo)null) + " " +
                          ((EventInfo)null == type.GetEvent("Changed")) + " " + ((ConstructorInfo)null == null) + " " + ((MethodBase)null != null));

        DateTimeOffset converted = new DateTime(2024, 1, 2, 3, 4, 5, DateTimeKind.Utc);
        DateTimeOffset unspecified = new DateTime(2024, 1, 2, 3, 4, 5);
        Console.WriteLine(converted.ToString("o") + " " + (unspecified.DateTime == new DateTime(2024, 1, 2, 3, 4, 5)) + " " + (unspecified == new DateTimeOffset(new DateTime(2024, 1, 2, 3, 4, 5))));
        Console.WriteLine(+TimeSpan.FromHours(-2) + " " + (+TimeSpan.MinValue == TimeSpan.MinValue));
        Console.WriteLine(new DateTime(2024, 7, 1, 0, 0, 0, DateTimeKind.Utc).IsDaylightSavingTime() + " " + new DateTime(2024, 1, 1, 0, 0, 0, DateTimeKind.Utc).IsDaylightSavingTime());

        Thread current = Thread.CurrentThread;
        Console.WriteLine((current.CurrentCulture == CultureInfo.CurrentCulture) + " " + (current.CurrentUICulture == CultureInfo.CurrentUICulture));
        current.CurrentCulture = CultureInfo.InvariantCulture;
        current.CurrentUICulture = CultureInfo.InvariantCulture;
        Console.WriteLine(CultureInfo.CurrentCulture.Name + "|" + CultureInfo.CurrentUICulture.Name + "|" + (current.CurrentCulture == CultureInfo.InvariantCulture));
        try
        {
            current.CurrentCulture = null;
        }
        catch (ArgumentNullException e)
        {
            Console.WriteLine(e.GetType().Name + " " + e.ParamName);
        }

        CultureInfo seenCulture = null;
        CultureInfo seenUICulture = null;
        Thread worker = new Thread(() =>
        {
            seenCulture = CultureInfo.CurrentCulture;
            seenUICulture = Thread.CurrentThread.CurrentUICulture;
        });
        Report(() => worker.CurrentCulture);
        Report(() => worker.CurrentUICulture);
        Report(() => worker.CurrentUICulture = null);
        CultureInfo custom = new CultureInfo("");
        worker.CurrentCulture = custom;
        worker.Start();
        worker.Join();
        Console.WriteLine(ReferenceEquals(seenCulture, custom) + " " + (seenUICulture == CultureInfo.InvariantCulture));
        Report(() => worker.CurrentCulture = custom);
        Report(() => worker.CurrentUICulture = custom);
    }

    static void Report(Func<object> action)
    {
        try
        {
            action();
            Console.WriteLine("no exception");
        }
        catch (Exception e)
        {
            Console.WriteLine(e.GetType().Name + ": " + e.Message);
        }
    }
}
