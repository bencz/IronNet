using System;

class GenericParameterOwner
{
    public static T Identity<T>(T value)
    {
        return value;
    }
}

class GenericParameterReflectionTest
{
    static int Main()
    {
        Type parameter = typeof(GenericParameterOwner).GetMethod("Identity").GetGenericArguments()[0];
        Console.WriteLine("Method generic parameter DeclaringType: " + (parameter.DeclaringType == null ? "null" : parameter.DeclaringType.Name));

        object typeObject = typeof(int);
        Console.WriteLine("Runtime type of a Type object: " + typeObject.GetType().Name);
        return 0;
    }
}
