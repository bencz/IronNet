using System.Globalization;

namespace System.Threading
{
    // The part of .NET's ExecutionContext the runtime flows so far: the current culture and UI culture (AsyncLocal values
    // in .NET). They are captured where .NET captures the context (Thread.Start, task creation, await) and applied
    // where the work runs.
    internal readonly struct FlowedCultures
    {
        private readonly CultureInfo _culture;
        private readonly CultureInfo _uiCulture;

        private FlowedCultures(CultureInfo culture, CultureInfo uiCulture)
        {
            _culture = culture;
            _uiCulture = uiCulture;
        }

        internal static FlowedCultures Capture()
        {
            Thread thread = Thread.CurrentThread;
            return new FlowedCultures(thread._currentCulture, thread._currentUICulture);
        }

        // Makes these the current thread's cultures and returns the ones they replace.
        internal FlowedCultures Apply()
        {
            Thread thread = Thread.CurrentThread;
            FlowedCultures previous = new FlowedCultures(thread._currentCulture, thread._currentUICulture);
            thread._currentCulture = _culture;
            thread._currentUICulture = _uiCulture;
            return previous;
        }

        internal void ApplyTo(Thread thread)
        {
            thread._currentCulture = _culture;
            thread._currentUICulture = _uiCulture;
        }
    }
}
