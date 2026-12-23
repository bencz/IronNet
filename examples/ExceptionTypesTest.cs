using System;
using System.Threading;

class ExceptionTypesTest
{
    static void Show(Exception exception)
    {
        Console.WriteLine(exception.GetType().FullName + " | " + exception.Message);
    }

    static int Main()
    {
        Show(new MemberAccessException());
        Show(new MissingMemberException());
        Show(new MissingMemberException("Owner", "Member"));
        Show(new MissingMethodException());
        Show(new MissingMethodException("Owner", "Method"));
        Show(new MissingMethodException(null, "Method"));
        Show(new MissingFieldException());
        Show(new MissingFieldException("Owner", "Field"));
        Show(new TypeLoadException());
        Show(new InvalidProgramException());
        Show(new BadImageFormatException());
        Show(new SynchronizationLockException());
        Show(new ThreadStateException());
        Show(new TypeInitializationException("Some.Type", new Exception("cause")));
        Show(new ArrayTypeMismatchException());
        Show(new PlatformNotSupportedException());
        Console.WriteLine("TypeLoadException.TypeName: [" + new TypeLoadException("x").TypeName + "]");
        Console.WriteLine("TypeInitializationException.TypeName: " + new TypeInitializationException("Some.Type", null).TypeName);
        Console.WriteLine(new BadImageFormatException("bad", "image.dll").ToString());
        Console.WriteLine(new Exception("outer", new InvalidOperationException("inner")).ToString());
        Console.WriteLine(new Exception("").ToString());
        Console.WriteLine(new NotSupportedException("message", new Exception("inner")).InnerException.Message);
        Console.WriteLine("[" + new NotSupportedException(null, new Exception("inner")).Message + "]");
        Console.WriteLine("[" + new MissingMemberException(null, (string)null).Message + "]");
        Console.WriteLine("[" + new MissingMethodException(null, (string)null).Message + "]");
        Console.WriteLine("[" + new MissingFieldException(null, (string)null).Message + "]");
        Console.WriteLine("[" + new MissingMethodException("C", "M").Message + "]");
        Console.WriteLine("[" + new MissingFieldException("C", "F").Message + "]");
        Console.WriteLine(new BadImageFormatException("message", "file.dll", new Exception("inner")).ToString());
        Console.WriteLine(new BadImageFormatException("message", "").ToString());
        Console.WriteLine(new BadImageFormatException(null, "file.dll").ToString());
        return 0;
    }
}
