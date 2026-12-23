namespace System.Threading
{
    // A unit of work the thread pool runs; Task and the timer queue queue themselves without a wrapper.
    internal interface IThreadPoolWorkItem
    {
        void Execute();
    }
}
