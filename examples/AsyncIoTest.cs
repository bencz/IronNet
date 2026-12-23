using System;
using System.IO;
using System.Text;
using System.Threading;
using System.Threading.Tasks;

// The asynchronous members of TextWriter, TextReader, StringWriter, StringReader, Stream and MemoryStream against
// .NET: the base classes run the synchronous member on the thread pool (a Stream serializes its reads and writes),
// StringWriter, StringReader, MemoryStream, TextWriter.Synchronized and the Null instances complete at once (MemoryStream
// reuses its last read task for the same count), a canceled token gives a canceled task, and the argument checks.
class AsyncIoTest
{
    class SlowStream : Stream
    {
        private readonly MemoryStream _inner = new MemoryStream();
        public int Writes;

        public override bool CanRead => true;
        public override bool CanSeek => true;
        public override bool CanWrite => true;
        public override long Length => _inner.Length;

        public override long Position
        {
            get => _inner.Position;
            set => _inner.Position = value;
        }

        public override int Read(byte[] buffer, int offset, int count)
        {
            Thread.Sleep(5);
            return _inner.Read(buffer, offset, count);
        }

        public override void Write(byte[] buffer, int offset, int count)
        {
            Interlocked.Increment(ref Writes);
            Thread.Sleep(5);
            _inner.Write(buffer, offset, count);
        }

        public override void Flush()
        {
        }

        public override long Seek(long offset, SeekOrigin origin) => _inner.Seek(offset, origin);

        public override void SetLength(long value) => _inner.SetLength(value);
    }

    class CharWriter : TextWriter
    {
        public readonly StringBuilder Text = new StringBuilder();

        public override Encoding Encoding => Encoding.UTF8;

        public override void Write(char value)
        {
            Text.Append(value);
        }
    }

    class CharReader : TextReader
    {
        private readonly string _text;
        private int _position;

        public CharReader(string text)
        {
            _text = text;
        }

        public override int Peek() => _position < _text.Length ? _text[_position] : -1;

        public override int Read() => _position < _text.Length ? _text[_position++] : -1;
    }

    static void T(string label, Func<object> f)
    {
        try
        {
            Console.WriteLine(label + " -> " + f());
        }
        catch (Exception e)
        {
            Console.WriteLine(label + " !! " + e.GetType().Name + ": " + e.Message.Replace("\n", " "));
        }
    }

    static async Task<string> RunAsync()
    {
        CharWriter writer = new CharWriter();
        await writer.WriteAsync('a');
        await writer.WriteAsync("bc");
        await writer.WriteAsync(new[] { 'd', 'e' });
        await writer.WriteAsync(new[] { 'x', 'f', 'y' }, 1, 1);
        await writer.WriteAsync((char[])null);
        await writer.WriteLineAsync();
        await writer.WriteLineAsync('g');
        await writer.WriteLineAsync("h");
        await writer.WriteLineAsync(new[] { 'i' });
        await writer.WriteLineAsync(new[] { 'z', 'j' }, 1, 1);
        await writer.WriteLineAsync((char[])null);
        await writer.FlushAsync();
        string written = writer.Text.ToString().Replace("\n", "|");

        StringWriter stringWriter = new StringWriter();
        Task first = stringWriter.WriteAsync("x");
        Task second = stringWriter.WriteLineAsync('y');
        Console.WriteLine("stringwriter " + (first.IsCompleted && second.IsCompleted) + " " + stringWriter.ToString().Replace("\n", "|") + " " + (stringWriter.FlushAsync() == Task.CompletedTask));

        CharReader reader = new CharReader("line1\nline2\nrest of text");
        Console.WriteLine(await reader.ReadLineAsync());
        char[] buffer = new char[3];
        Console.WriteLine(await reader.ReadAsync(buffer, 0, 3) + new string(buffer));
        Console.WriteLine(await reader.ReadBlockAsync(buffer, 0, 3) + new string(buffer).Replace("\n", "|"));
        Console.WriteLine("[" + await reader.ReadToEndAsync() + "]");

        StringReader stringReader = new StringReader("a\nbcdef");
        Task<string> line = stringReader.ReadLineAsync();
        Console.WriteLine("stringreader " + line.IsCompleted + " " + line.Result + " " + await stringReader.ReadAsync(buffer, 0, 2) + " " + await stringReader.ReadBlockAsync(buffer, 0, 3) + " [" +
                          await stringReader.ReadToEndAsync() + "]");

        MemoryStream memory = new MemoryStream();
        await memory.WriteAsync(new byte[] { 1, 2, 3, 4 }, 0, 4);
        memory.Position = 0;
        byte[] bytes = new byte[2];
        Task<int> readA = memory.ReadAsync(bytes, 0, 2);
        Task<int> readB = memory.ReadAsync(bytes, 0, 2);
        Console.WriteLine("memorystream " + readA.Result + " " + readB.Result + " " + ReferenceEquals(readA, readB) + " " + bytes[1]);
        memory.Position = 0;
        MemoryStream copy = new MemoryStream();
        await memory.CopyToAsync(copy);
        Console.WriteLine("copy " + copy.Length + " " + memory.Position);
        await memory.FlushAsync();

        SlowStream slow = new SlowStream();
        Task[] writes = new Task[5];
        for (int i = 0; i < writes.Length; i++)
        {
            writes[i] = slow.WriteAsync(new byte[] { (byte)i }, 0, 1);
        }
        await Task.WhenAll(writes);
        slow.Position = 0;
        byte[] got = new byte[5];
        int n = await slow.ReadAsync(got, 0, 5);
        Console.WriteLine("slow " + n + " " + BitConverter.ToString(got) + " " + slow.Writes);
        slow.Position = 0;
        MemoryStream slowCopy = new MemoryStream();
        await slow.CopyToAsync(slowCopy, 2);
        Console.WriteLine("slow copy " + slowCopy.Length);
        await slow.FlushAsync();

        CancellationTokenSource source = new CancellationTokenSource();
        source.Cancel();
        Console.WriteLine("canceled " + slow.ReadAsync(got, 0, 1, source.Token).IsCanceled + " " + slow.WriteAsync(got, 0, 1, source.Token).IsCanceled + " " +
                          memory.ReadAsync(got, 0, 1, source.Token).IsCanceled + " " + memory.FlushAsync(source.Token).IsCanceled);
        return written;
    }

    static void Main()
    {
        Console.WriteLine(RunAsync().Result);
        MemoryStream readOnly = new MemoryStream(new byte[4], false);
        T("ro write", () => readOnly.WriteAsync(new byte[1], 0, 1).Exception.InnerException.GetType().Name);
        T("bad args", () => readOnly.ReadAsync(null, 0, 1));
        T("bad off", () => readOnly.ReadAsync(new byte[2], -1, 1));
        T("bad count", () => readOnly.ReadAsync(new byte[2], 1, 2));
        T("neg count", () => readOnly.ReadAsync(new byte[2], 0, -1));
        T("copy null", () => readOnly.CopyToAsync(null));
        T("copy size", () => readOnly.CopyToAsync(new MemoryStream(), 0));
        T("copy ro dest", () => readOnly.CopyToAsync(new MemoryStream(new byte[1], false)));
        MemoryStream closed = new MemoryStream();
        closed.Dispose();
        T("copy closed dest", () => new MemoryStream().CopyToAsync(closed));
        T("copy closed src", () => closed.CopyToAsync(new MemoryStream()));
        T("reader args", () => new StringReader("x").ReadAsync(null, 0, 1));
        T("null reader", () => TextReader.Null.ReadAsync(new char[1], 0, 2).Result);
        T("slow read args", () => new SlowStream().ReadAsync(new byte[1], 0, 2));
        T("text null", () => TextWriter.Null.WriteAsync("x").IsCompleted);
        T("sync writer", () => TextWriter.Synchronized(new StringWriter()).WriteLineAsync("q").IsCompleted);
    }
}
