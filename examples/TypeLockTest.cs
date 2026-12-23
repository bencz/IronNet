using System;
using System.Collections.Generic;
using System.Threading;

// lock (typeof(T)) takes the monitor of the type's System.Type object. Locking a type must not disturb the type
// declared before it: its static constructor still runs once, when first needed. Also a generic instantiation, nested
// locks, Monitor.IsEntered, Wait and Pulse on a Type, and mutual exclusion between two threads.
static class Before
{
    public static int Value;

    static Before()
    {
        Value = 42;
        Console.WriteLine("Before's static constructor runs");
    }
}

static class Locked
{
    public static int Counter;
}

static class TypeLockTest
{
    static void Main()
    {
        lock (typeof(Locked))
        {
            Console.WriteLine("Holding typeof(Locked): " + Monitor.IsEntered(typeof(Locked)));
            lock (typeof(List<int>))
            {
                Console.WriteLine("Holding typeof(List<int>) inside it: " + Monitor.IsEntered(typeof(List<int>)));
            }
        }
        Console.WriteLine("Released: " + Monitor.IsEntered(typeof(Locked)) + " " + Monitor.IsEntered(typeof(List<int>)));
        Console.WriteLine("Before.Value: " + Before.Value);
        Console.WriteLine("Before.Value again: " + Before.Value);

        bool pulsed = false;
        Thread waiter = new Thread(() =>
        {
            lock (typeof(Locked))
            {
                while (!pulsed)
                {
                    Monitor.Wait(typeof(Locked));
                }
            }
        });
        waiter.Start();
        Thread.Sleep(20);
        lock (typeof(Locked))
        {
            pulsed = true;
            Monitor.PulseAll(typeof(Locked));
        }
        Console.WriteLine("Waiter woken: " + waiter.Join(10000));

        Thread[] workers = new Thread[4];
        for (int i = 0; i < workers.Length; i++)
        {
            workers[i] = new Thread(() =>
            {
                for (int j = 0; j < 1000; j++)
                {
                    lock (typeof(Locked))
                    {
                        int seen = Locked.Counter;
                        Thread.Sleep(0);
                        Locked.Counter = seen + 1;
                    }
                }
            });
            workers[i].Start();
        }
        foreach (Thread worker in workers)
        {
            worker.Join();
        }
        Console.WriteLine("Counter under lock (typeof(Locked)): " + Locked.Counter);
    }
}
