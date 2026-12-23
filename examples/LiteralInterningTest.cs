using System;

class Other
{
    public static string Literal() { return "shared literal"; }
}

class LiteralInterningTest
{
    static string Literal() { return "shared literal"; }

    static int Main()
    {
        string a = Literal();
        string b = Other.Literal();
        string built = new string(new char[] { 's', 'h', 'a', 'r', 'e', 'd' }) + " literal";

        Console.WriteLine("same literal in two methods: " + ReferenceEquals(a, b));
        Console.WriteLine("same literal twice: " + ReferenceEquals(Literal(), Literal()));
        Console.WriteLine("built string equal: " + (built == a));
        Console.WriteLine("built string same object: " + ReferenceEquals(built, a));

        object first = null;
        bool alwaysSame = true;
        for (int i = 0; i < 1000; i++)
        {
            object current = "loop literal";
            if (first == null)
            {
                first = current;
            }
            alwaysSame &= ReferenceEquals(first, current);
        }
        Console.WriteLine("loop literal always the same object: " + alwaysSame);
        Console.WriteLine("empty literal is String.Empty: " + ReferenceEquals("", string.Empty));
        return 0;
    }
}
