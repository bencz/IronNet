using System.Runtime.CompilerServices;

namespace System.Reflection
{
    internal sealed class RuntimeAssembly : Assembly
    {
        private IntPtr _handle;

        internal RuntimeAssembly(IntPtr handle)
        {
            _handle = handle;
        }

        private string _fullName;

        public override string FullName => _fullName ??= GetName().FullName;

        public override AssemblyName GetName(bool copiedName)
        {
            AssemblyName name = new AssemblyName();
            name.Name = GetSimpleName();
            long version = GetVersionCore();
            name.Version = new Version((int)((version >> 48) & 0xFFFF), (int)((version >> 32) & 0xFFFF), (int)((version >> 16) & 0xFFFF), (int)(version & 0xFFFF));
            name.CultureName = GetCultureName();
            name.SetPublicKey(GetPublicKeyCore());
            return name;
        }

        // The assembly the identity binds to, or FileNotFoundException with CoreCLR's message.
        internal static Assembly LoadByName(AssemblyName assemblyRef)
        {
            if (string.IsNullOrEmpty(assemblyRef.Name))
            {
                throw new ArgumentException(SR.Format_StringZeroLength);
            }

            Version version = assemblyRef.Version;
            Assembly assembly = LoadCore(assemblyRef.Name, assemblyRef.CultureName,
                                         version == null ? -1 : version.Major, version == null ? -1 : version.Minor,
                                         version == null ? -1 : version.Build, version == null ? -1 : version.Revision);
            if (assembly == null)
            {
                throw new IO.FileNotFoundException(null, BindingDisplayName(assemblyRef, version, assemblyRef.GetPublicKeyToken()));
            }
            return assembly;
        }

        // The name CoreCLR's binder reports: the culture and the token always appear (neutral and null when not given),
        // and missing version components as 65535.
        private static string BindingDisplayName(AssemblyName assemblyRef, Version version, byte[] token)
        {
            string name = AssemblyNameFormatter.ComputeDisplayName(assemblyRef.Name, null, assemblyRef.CultureName ?? string.Empty, token ?? Array.Empty<byte>());
            if (version == null)
            {
                return name;
            }

            // The escaped name cannot contain ", Culture=", so the version goes right before the first one.
            string shown = ", Version=" + version.Major + "." + version.Minor + "." + (version.Build < 0 ? ushort.MaxValue : version.Build) + "." +
                           (version.Revision < 0 ? ushort.MaxValue : version.Revision);
            return name.Insert(name.IndexOf(", Culture=", StringComparison.Ordinal), shown);
        }

        [MethodImpl(MethodImplOptions.InternalCall)]
        private extern string GetSimpleName();

        [MethodImpl(MethodImplOptions.InternalCall)]
        private extern string GetCultureName();

        // Major, minor, build and revision as the 16-bit fields of a long, major highest.
        [MethodImpl(MethodImplOptions.InternalCall)]
        private extern long GetVersionCore();

        // A copy of the public key, empty when the assembly has none.
        [MethodImpl(MethodImplOptions.InternalCall)]
        private extern byte[] GetPublicKeyCore();

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern Assembly LoadCore(string name, string cultureName, int major, int minor, int build, int revision);

        public override extern string Location
        {
            [MethodImpl(MethodImplOptions.InternalCall)]
            get;
        }

        [MethodImpl(MethodImplOptions.InternalCall)]
        public override extern Type[] GetTypes();

        [MethodImpl(MethodImplOptions.InternalCall)]
        protected override extern Type GetTypeCore(string name, bool ignoreCase);
    }
}
