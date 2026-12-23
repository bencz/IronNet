using System;
using System.Collections.Generic;
using System.Reflection;

class DeepSignatureTest
{
    // A 100-level jagged array and 30 nested generic instantiations: deep signatures that real compilers emit.
    static int[][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][][] s_jagged;
    static List<List<List<List<List<List<List<List<List<List<List<List<List<List<List<List<List<List<List<List<List<List<List<List<List<List<List<List<List<List<int>>>>>>>>>>>>>>>>>>>>>>>>>>>>>> s_nested;

    static int ArrayDepth(Type type, out Type element)
    {
        int depth = 0;
        while (type.IsArray)
        {
            type = type.GetElementType();
            depth++;
        }
        element = type;
        return depth;
    }

    static int Main()
    {
        s_jagged = null;
        s_nested = null;
        Console.WriteLine("jagged field is null: " + (s_jagged == null));
        Console.WriteLine("nested field is null: " + (s_nested == null));

        FieldInfo field = typeof(DeepSignatureTest).GetField("s_jagged", BindingFlags.NonPublic | BindingFlags.Static);
        Type element;
        Console.WriteLine("array depth: " + ArrayDepth(field.FieldType, out element));
        Console.WriteLine("element type: " + element.FullName);

        Type nested = typeof(DeepSignatureTest).GetField("s_nested", BindingFlags.NonPublic | BindingFlags.Static).FieldType;
        int genericDepth = 0;
        while (nested.IsGenericType)
        {
            nested = nested.GetGenericArguments()[0];
            genericDepth++;
        }
        Console.WriteLine("generic depth: " + genericDepth);
        Console.WriteLine("innermost argument: " + nested.FullName);
        return 0;
    }
}
