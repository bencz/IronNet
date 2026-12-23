using System.Runtime.CompilerServices;

namespace System.Reflection
{
    /// <summary>
    /// Represents an assembly, which is a reusable, versionable, and self-describing building block
    /// </summary>
    public abstract class Assembly
    {
        public abstract string FullName { get; }
        public abstract string Location { get; }

        public virtual string CodeBase => Location;

        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern Assembly GetExecutingAssembly();

        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern Assembly GetCallingAssembly();

        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern Assembly GetEntryAssembly();

        public abstract Type[] GetTypes();

        public virtual Type GetType(string name)
        {
            return GetType(name, false, false);
        }

        public virtual Type GetType(string name, bool throwOnError)
        {
            return GetType(name, throwOnError, false);
        }

        public virtual Type GetType(string name, bool throwOnError, bool ignoreCase)
        {
            if (name == null)
            {
                throw new ArgumentNullException("name");
            }

            Type type = GetTypeCore(name, ignoreCase);
            if (type != null)
            {
                return type;
            }
            if (throwOnError)
            {
                throw new TypeLoadException("Type not found: " + name);
            }

            return null;
        }

        protected abstract Type GetTypeCore(string name, bool ignoreCase);

        // Reference equality, as .NET's Assembly.Equals and GetHashCode (RuntimeAssembly does not override them).
        public override bool Equals(object o) => base.Equals(o);

        public override int GetHashCode() => base.GetHashCode();

        public static bool operator ==(Assembly left, Assembly right)
        {
            if (right is null)
            {
                return left is null;
            }

            if ((object)left == right)
            {
                return true;
            }

            return left is not null && left.Equals(right);
        }

        public static bool operator !=(Assembly left, Assembly right) => !(left == right);

        public static Assembly GetAssembly(Type type)
        {
            ArgumentNullException.ThrowIfNull(type);
            return type.Assembly;
        }

        // The assembly whose metadata defines the type (Type.Assembly maps arrays and constructed generic types first).
        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern Assembly GetAssemblyCore(Type type);

        public virtual AssemblyName GetName() => GetName(copiedName: false);

        public virtual AssemblyName GetName(bool copiedName)
        {
            throw new NotImplementedException();
        }

        // The AssemblyName constructor checks the string, as in .NET (its parameter is assemblyName).
        public static Assembly Load(string assemblyString)
        {
            return Load(new AssemblyName(assemblyString));
        }

        // Binds the identity as CoreCLR's binder does (iron_domain_bind_assembly): an assembly already loaded or found
        // beside the application with that name (without case) and culture and at least that version; public key
        // tokens are not compared. The contract facades (mscorlib, netstandard, System.Runtime) bind to the corlib.
        public static Assembly Load(AssemblyName assemblyRef)
        {
            ArgumentNullException.ThrowIfNull(assemblyRef);
            return RuntimeAssembly.LoadByName(assemblyRef);
        }

        public override string ToString()
        {
            return FullName ?? "Assembly";
        }
    }
}
