// A library for examples/AssemblyCallerTest.cs: Assembly.GetExecutingAssembly and GetCallingAssembly seen from a method
// of another assembly than the program's, called directly, through another method of the library and through a
// delegate.
using System;
using System.Reflection;

namespace CallerLibrary
{
    public static class Probe
    {
        public static string Executing()
        {
            return Assembly.GetExecutingAssembly().GetName().Name;
        }

        public static string Calling()
        {
            return Assembly.GetCallingAssembly().GetName().Name;
        }

        public static string CallingThroughLibrary()
        {
            return Calling();
        }

        public static string Run(Func<string> callback)
        {
            return callback();
        }
    }
}
