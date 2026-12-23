using System;
using System.Threading;

class ThreadStartAfterMainTest
{
    const int ChainLength = 20;

    sealed class Link
    {
        readonly int _index;

        public Link(int index)
        {
            _index = index;
        }

        public void Run()
        {
            if (_index == 0)
            {
                Thread.Sleep(50);
            }
            Console.WriteLine("link " + _index);
            if (_index + 1 < ChainLength)
            {
                new Thread(new Link(_index + 1).Run).Start();
            }
            else
            {
                Console.WriteLine("chain done");
            }
        }
    }

    // Each foreground thread starts the next one and ends without being joined, while the host already waits for the
    // foreground threads after Main has returned: the process must wait for the whole chain.
    static void Main()
    {
        new Thread(new Link(0).Run).Start();
        Console.WriteLine("main returns");
    }
}
