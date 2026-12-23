using System;
using System.IO;
using System.Reflection;

// Assembly.Load and AssemblyName against .NET: binding by display name or AssemblyName (case-insensitive name, minimum
// version, public key tokens ignored), the contract facades loading, FileNotFoundException with the binder's display name when nothing binds,
// the argument checks, and the display-name parser and formatter (quotes, escapes, duplicates, version forms, public
// key tokens, unknown attributes, FileLoadException for an invalid name). A culture other than the neutral one throws
// CultureNotFoundException, as in .NET's invariant globalization mode.
class AssemblyLoadTest
{
    static void T(string label, Func<object> f)
    {
        try
        {
            Console.WriteLine(label + " -> " + f());
        }
        catch (Exception e)
        {
            Console.WriteLine(label + " !! " + e.GetType().Name + ": " + e.Message.Replace("\n", "\\n"));
            if (e is FileNotFoundException notFound)
            {
                Console.WriteLine("   file " + notFound.FileName + " " + notFound.HResult.ToString("X8"));
            }
        }
    }

    static void Main()
    {
        Assembly self = typeof(AssemblyLoadTest).Assembly;
        string selfName = self.GetName().Name;
        T("mscorlib", () => Assembly.Load("mscorlib") != null);
        T("netstandard", () => Assembly.Load("netstandard, Version=2.0.0.0, Culture=neutral, PublicKeyToken=cc7b13ffcd2ddd51") != null);
        T("System.Runtime", () => Assembly.Load(new AssemblyName("System.Runtime")) != null);
        T("missing", () => Assembly.Load("NoSuchAssembly"));
        T("missing full", () => Assembly.Load("NoSuchAssembly, Version=1.2.3.4, Culture=neutral, PublicKeyToken=0123456789abcdef"));
        T("missing name obj", () => Assembly.Load(new AssemblyName("NoSuch") { Version = new Version(1, 0) }));
        T("null string", () => Assembly.Load((string)null));
        T("null name", () => Assembly.Load((AssemblyName)null));
        T("empty", () => Assembly.Load(""));
        T("empty name obj", () => Assembly.Load(new AssemblyName()));
        T("bad", () => Assembly.Load("a, Version=x"));
        T("self", () => Assembly.Load(self.FullName) == self);
        T("self name", () => Assembly.Load(selfName) == self);
        T("self name obj", () => Assembly.Load(new AssemblyName(selfName) { Version = new Version(0, 0) }) == self);
        T("self any token", () => Assembly.Load(selfName + ", PublicKeyToken=0123456789abcdef") == self);
        T("self wrong version", () => Assembly.Load(selfName + ", Version=9.9.9.9"));
        T("case", () => Assembly.Load(selfName.ToUpperInvariant()) == self);
        T("self culture", () => Assembly.Load(selfName + ", Culture=fr"));
        T("parse culture", () => new AssemblyName("Foo, Culture=en-US").CultureName);
        T("self full name", () => self.FullName == self.GetName().FullName);
        T("self name parts", () => self.GetName().Name + "|" + self.GetName().Version + "|" + (self.GetName().CultureName == "") + "|" + self.GetName().GetPublicKeyToken().Length + "|" +
                                   self.GetName().GetPublicKey().Length + "|" + self.GetName().Flags + "|" + (self.GetName(true).FullName == self.FullName));

        AssemblyName parsed = new AssemblyName("Foo, Version=1.2, Culture=neutral, PublicKeyToken=b77a5c561934e089");
        T("parse", () => parsed.Name + "|" + parsed.Version + "|" + parsed.CultureName + "|" + BitConverter.ToString(parsed.GetPublicKeyToken()) + "|" + parsed.FullName + "|" + parsed);
        T("parse2", () => new AssemblyName("Foo").FullName + "|" + (new AssemblyName("Foo").Version == null) + "|" + (new AssemblyName("Foo").CultureName == null) + "|" +
                          (new AssemblyName("Foo").GetPublicKeyToken() == null));
        T("parse null token", () => BitConverter.ToString(new AssemblyName("Foo, PublicKeyToken=null").GetPublicKeyToken()) + "|" + new AssemblyName("Foo, PublicKeyToken=null").FullName);
        T("parse quoted", () => new AssemblyName("\"Foo, Bar\", Version=1.0.0.0").Name + "|" + new AssemblyName("\"Foo, Bar\", Version=1.0.0.0").FullName);
        T("parse escaped", () => new AssemblyName("Foo\\,Bar").Name + "|" + new AssemblyName("Foo\\,Bar").FullName);
        T("parse quote in name", () => new AssemblyName("'Foo\\'s'").Name + "|" + new AssemblyName("'Foo\\'s'").FullName + "|" + new AssemblyName(" \"Spaced \" ").FullName);
        T("parse dup", () => new AssemblyName("Foo, Version=1.0, Version=2.0"));
        T("parse bad token", () => new AssemblyName("Foo, PublicKeyToken=12"));
        T("parse bad hex", () => new AssemblyName("Foo, PublicKeyToken=0123456789abcdeg"));
        T("parse unknown", () => new AssemblyName("Foo, Bar=baz").FullName);
        T("parse spaces", () => new AssemblyName("  Foo ,  Version = 1.2.3.4 ").FullName);
        T("parse ver3", () => new AssemblyName("Foo, Version=1.2.3").Version);
        T("parse ver1", () => new AssemblyName("Foo, Version=1"));
        T("parse ver big", () => new AssemblyName("Foo, Version=1.65535"));
        T("parse empty", () => new AssemblyName(""));
        T("parse retargetable", () => new AssemblyName("Foo, Retargetable=Yes").FullName + "|" + new AssemblyName("Foo, Retargetable=Yes").Flags);
        T("parse arch", () => new AssemblyName("Foo, ProcessorArchitecture=MSIL").ProcessorArchitecture + "|" + new AssemblyName("Foo, ProcessorArchitecture=MSIL").FullName);
        T("parse bad arch", () => new AssemblyName("Foo, ProcessorArchitecture=sparc"));
        T("ctor default", () => new AssemblyName().FullName + "|" + new AssemblyName().VersionCompatibility);
        T("version set", () =>
        {
            AssemblyName name = new AssemblyName { Name = "X", Version = new Version(1, 2, 3, 4), CultureName = "" };
            name.SetPublicKeyToken(new byte[] { 1, 2, 3, 4, 5, 6, 7, 8 });
            return name.FullName + "|" + ((AssemblyName)name.Clone()).FullName;
        });
        T("ecma key", () =>
        {
            AssemblyName name = new AssemblyName("Y");
            name.SetPublicKey(new byte[] { 0, 0, 0, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0 });
            return name.FullName + "|" + BitConverter.ToString(name.GetPublicKeyToken()) + "|" + name.Flags;
        });
        T("bad key", () =>
        {
            AssemblyName name = new AssemblyName("Z");
            name.SetPublicKey(new byte[] { 1, 2, 3 });
            return name.FullName;
        });
        T("codebase", () => new AssemblyName { CodeBase = "file:///a b/é%.dll" }.EscapedCodeBase);
        T("reference matches", () => AssemblyName.ReferenceMatchesDefinition(new AssemblyName("Foo, Version=1.0"), new AssemblyName("FOO, Version=2.0")));
        T("file load", () => new FileLoadException(null, "x.dll").Message + "|" + new FileLoadException().Message + "|" + new FileNotFoundException().Message);
        T("file not found", () => new FileNotFoundException("m", "file.txt").ToString().Replace("\n", "\\n") + "|" + new FileNotFoundException(null, "f.txt").Message.Replace("\n", "\\n"));
    }
}
