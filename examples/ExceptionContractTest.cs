using System;
using System.Collections;
using System.Collections.Generic;

// The exception hierarchy against .NET: constructors, default and composed messages, ParamName and ActualValue, the
// HResult of each type, Data, InnerException in ToString, and the messages of the argument helpers.
class ExceptionContractTest
{
    static void Show(Exception e)
    {
        string param = e is ArgumentException ae ? " param=" + (ae.ParamName ?? "null") : "";
        Console.WriteLine(e.GetType().FullName + " hr=" + e.HResult.ToString("X8") + param + " msg=[" + e.Message.Replace(Environment.NewLine, "|") + "]");
    }

    static void Main()
    {
        Show(new Exception());
        Show(new Exception(null));
        Show(new SystemException());
        Show(new ApplicationException());
        Show(new ArgumentException());
        Show(new ArgumentException("bad", "arg"));
        Show(new ArgumentException(null, "arg"));
        Show(new ArgumentException("bad", "arg", new Exception("inner")));
        Show(new ArgumentNullException());
        Show(new ArgumentNullException("p"));
        Show(new ArgumentNullException("p", "custom"));
        Show(new ArgumentNullException("msg", new Exception()));
        Show(new ArgumentOutOfRangeException());
        Show(new ArgumentOutOfRangeException("p"));
        Show(new ArgumentOutOfRangeException("p", "custom"));
        Show(new ArgumentOutOfRangeException("p", 42, "too big"));
        Console.WriteLine(new ArgumentOutOfRangeException("p", 42, null).ActualValue);
        Show(new InvalidOperationException());
        Show(new InvalidOperationException(null));
        Show(new ObjectDisposedException("obj"));
        Show(new ObjectDisposedException(null));
        Show(new ObjectDisposedException("obj", "gone"));
        Show(new NotSupportedException());
        Show(new NotImplementedException());
        Show(new NullReferenceException());
        Show(new IndexOutOfRangeException());
        Show(new InvalidCastException());
        Show(new FormatException());
        Show(new OverflowException());
        Show(new DivideByZeroException());
        Show(new ArithmeticException());
        Show(new OutOfMemoryException());
        Show(new RankException());
        Show(new ArrayTypeMismatchException());
        Show(new TimeoutException());
        Show(new PlatformNotSupportedException());
        Show(new UnauthorizedAccessException());
        Show(new KeyNotFoundException());
        Show(new OperationCanceledException());
        Show(new MissingMethodException());
        Show(new MissingMethodException("Type", "Method"));
        Show(new MissingFieldException("Type", "Field"));
        Show(new MissingMemberException("Type", "Member"));
        Show(new FieldAccessException());
        Show(new MethodAccessException());
        Show(new MemberAccessException());

        Exception outer = new InvalidOperationException("outer", new ArgumentNullException("x"));
        Console.WriteLine(outer.ToString().Replace(Environment.NewLine, "|"));
        Console.WriteLine(outer.GetBaseException().GetType().Name + " " + (outer.InnerException is ArgumentNullException));

        Exception withData = new Exception("data");
        withData.Data["key"] = 1;
        withData.Data.Add("other", "two");
        foreach (DictionaryEntry entry in withData.Data)
        {
            Console.WriteLine(entry.Key + "=" + entry.Value);
        }
        Console.WriteLine(withData.Data.Count + " " + withData.Data.Contains("key") + " " + (withData.HelpLink == null));
        withData.HelpLink = "help";
        withData.HResult = 7;
        Console.WriteLine(withData.HelpLink + " " + withData.HResult);

        try
        {
            withData.Data.Add("key", 3);
        }
        catch (ArgumentException e)
        {
            Show(e);
        }

        try
        {
            ArgumentNullException.ThrowIfNull((object)null, "value");
        }
        catch (ArgumentNullException e)
        {
            Show(e);
        }

        try
        {
            ArgumentException.ThrowIfNullOrEmpty("", "text");
        }
        catch (ArgumentException e)
        {
            Show(e);
        }

        try
        {
            "abc".Substring(-1);
        }
        catch (ArgumentOutOfRangeException e)
        {
            Show(e);
            Console.WriteLine(e.ActualValue);
        }
    }
}
