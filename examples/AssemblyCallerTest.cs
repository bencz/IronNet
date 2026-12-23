// Assembly.GetExecutingAssembly and GetCallingAssembly across assemblies (examples/lib/CallerLibrary.cs): the method
// that asks and its caller are found among the frames of both engines.
using System;
using System.Reflection;
using CallerLibrary;

class AssemblyCallerTest
{
    static string Calling()
    {
        return Assembly.GetCallingAssembly().GetName().Name;
    }

    static void Main()
    {
        Console.WriteLine("executing in library: " + Probe.Executing());
        Console.WriteLine("calling from program: " + Probe.Calling());
        Console.WriteLine("calling from library: " + Probe.CallingThroughLibrary());
        Console.WriteLine("executing in program: " + Assembly.GetExecutingAssembly().GetName().Name);
        Console.WriteLine("library calls program: " + Probe.Run(Calling));
        Console.WriteLine("delegate in library: " + Probe.Run(Probe.Calling));
    }
}
