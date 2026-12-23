using System;
using System.Text;

// StringBuilder appends, concatenation, Length and the indexer.
class Strings
{
    static void Main(string[] args)
    {
        int scale = args.Length > 0 ? int.Parse(args[0]) : 1;
        int n = 300000 * scale;
        StringBuilder builder = new StringBuilder();
        for (int i = 0; i < n; i++)
        {
            builder.Append((char)('a' + i % 26));
            if (i % 100 == 0)
            {
                builder.Append(i);
            }
        }
        string text = builder.ToString();
        long sum = 0;
        for (int i = 0; i < text.Length; i++)
        {
            sum += text[i];
        }
        Console.WriteLine("builder " + text.Length + " " + sum);
        string s = "";
        for (int i = 0; i < 5000 * scale; i++)
        {
            s = s + (char)('A' + i % 26);
            if (s.Length > 100)
            {
                s = s.Substring(50);
            }
        }
        Console.WriteLine("concat " + s.Length + " " + s);
    }
}
