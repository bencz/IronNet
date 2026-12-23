using System;
using System.IO;

class MemoryStreamLimitTest
{
    static int Main()
    {
        MemoryStream stream = new MemoryStream();
        stream.Position = int.MaxValue;
        try
        {
            stream.WriteByte(1);
            Console.WriteLine("WriteByte at Int32.MaxValue: no exception");
        }
        catch (Exception exception)
        {
            Console.WriteLine("WriteByte at Int32.MaxValue: " + exception.GetType().Name);
        }
        return 0;
    }
}
