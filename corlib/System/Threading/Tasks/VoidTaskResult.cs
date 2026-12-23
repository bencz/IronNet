namespace System.Threading.Tasks
{
    // The result type of the task of an async method without a result and of Task.CompletedTask, as in .NET, so that
    // such a task is a Task<VoidTaskResult> and not a Task<object>.
    internal readonly struct VoidTaskResult
    {
    }
}
