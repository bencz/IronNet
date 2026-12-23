using System;

// Console.Out against .NET: a high surrogate that ends a write waits for its low half, and Flush writes it as a lone
// surrogate (U+FFFD in UTF-8), so a low half written after the flush is lone too; without a flush the pair joins.
class ConsoleFlushTest
{
    static void Main()
    {
        Console.Write('\ud83d');
        Console.Out.Flush();
        Console.Write('\ude00');
        Console.WriteLine("|");
        Console.Write('\ud83d');
        Console.Write('\ude00');
        Console.WriteLine("|");
        Console.Write("a\ud83d");
        Console.Out.Flush();
        Console.Out.Flush();
        Console.WriteLine("b|");
        Console.Write("\ud83d");
        Console.WriteLine("\ude00|");
    }
}
