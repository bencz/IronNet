using System.Runtime.CompilerServices;

namespace System.Diagnostics
{
    /// <summary>
    /// Provides a set of methods and properties for measuring elapsed time
    /// </summary>
    public class Stopwatch
    {
        private long _startTimestamp;
        private long _elapsed;
        private bool _isRunning;

        // Timestamps are 100 ns ticks of a monotonic clock that the platform layer reads in milliseconds.
        public static readonly long Frequency = 10000000;
        public static readonly bool IsHighResolution = false;

        public Stopwatch()
        {
        }

        public void Start()
        {
            if (!_isRunning)
            {
                _startTimestamp = GetTimestamp();
                _isRunning = true;
            }
        }

        public void Stop()
        {
            if (_isRunning)
            {
                _elapsed += GetTimestamp() - _startTimestamp;
                _isRunning = false;
            }
        }

        public void Reset()
        {
            _elapsed = 0;
            _isRunning = false;
        }

        public void Restart()
        {
            _elapsed = 0;
            _startTimestamp = GetTimestamp();
            _isRunning = true;
        }

        public bool IsRunning => _isRunning;

        public TimeSpan Elapsed => new TimeSpan(ElapsedTicks);

        public long ElapsedMilliseconds => ElapsedTicks / (Frequency / 1000);

        public long ElapsedTicks
        {
            get
            {
                long elapsed = _elapsed;
                if (_isRunning)
                    elapsed += GetTimestamp() - _startTimestamp;
                return elapsed;
            }
        }

        public static Stopwatch StartNew()
        {
            Stopwatch sw = new Stopwatch();
            sw.Start();
            return sw;
        }

        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern long GetTimestamp();
    }
}
