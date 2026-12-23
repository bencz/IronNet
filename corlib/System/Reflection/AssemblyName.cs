using System.Runtime.CompilerServices;

namespace System.Reflection
{
    /// <summary>
    /// Describes an assembly's unique identity in full
    /// </summary>
    public sealed class AssemblyName
    {
        private string _publicKeyToken;

        public string Name { get; set; }
        public Version Version { get; set; }
        public string CultureName { get; set; }

        public AssemblyName()
        {
        }

        public AssemblyName(string assemblyName)
        {
            if (assemblyName == null)
            {
                throw new ArgumentNullException("assemblyName");
            }

            int commaIndex = assemblyName.IndexOf(',');
            Name = commaIndex >= 0 ? assemblyName.Substring(0, commaIndex) : assemblyName;
            int position = commaIndex >= 0 ? commaIndex + 1 : assemblyName.Length;
            while (position < assemblyName.Length)
            {
                while (position < assemblyName.Length && assemblyName[position] == ' ')
                {
                    position++;
                }

                int end = FindCharacter(assemblyName, ',', position);
                if (end < 0)
                {
                    end = assemblyName.Length;
                }

                if (MatchesPrefix(assemblyName, position, "Version="))
                {
                    Version = ParseVersion(assemblyName.Substring(position + 8, end - position - 8));
                }
                else if (MatchesPrefix(assemblyName, position, "Culture="))
                {
                    CultureName = assemblyName.Substring(position + 8, end - position - 8);
                }
                else if (MatchesPrefix(assemblyName, position, "PublicKeyToken="))
                {
                    _publicKeyToken = assemblyName.Substring(position + 15, end - position - 15);
                }

                position = end + 1;
            }
        }

        public string FullName
        {
            get
            {
                if (Name == null)
                {
                    return null;
                }

                string fullName = Name;
                if (Version != null)
                {
                    fullName += ", Version=" + Version;
                }
                if (CultureName != null)
                {
                    fullName += ", Culture=" + CultureName;
                }
                if (_publicKeyToken != null)
                {
                    fullName += ", PublicKeyToken=" + _publicKeyToken;
                }

                return fullName;
            }
        }

        private static int FindCharacter(string value, char character, int startIndex)
        {
            for (int index = startIndex; index < value.Length; index++)
            {
                if (value[index] == character)
                {
                    return index;
                }
            }

            return -1;
        }

        private static bool MatchesPrefix(string value, int startIndex, string prefix)
        {
            if (startIndex > value.Length - prefix.Length)
            {
                return false;
            }

            for (int index = 0; index < prefix.Length; index++)
            {
                if (value[startIndex + index] != prefix[index])
                {
                    return false;
                }
            }

            return true;
        }

        private static Version ParseVersion(string value)
        {
            int[] components = new int[4];
            int componentIndex = 0;
            int componentStart = 0;

            while (componentIndex < components.Length)
            {
                int separator = FindCharacter(value, '.', componentStart);
                int componentEnd = separator < 0 ? value.Length : separator;
                components[componentIndex++] = int.Parse(value.Substring(componentStart, componentEnd - componentStart));
                if (separator < 0)
                {
                    break;
                }

                componentStart = separator + 1;
            }

            if (componentIndex < 2)
            {
                throw new FormatException("An assembly version requires at least major and minor components.");
            }

            return new Version(components[0], components[1], componentIndex > 2 ? components[2] : 0, componentIndex > 3 ? components[3] : 0);
        }

        public override string ToString()
        {
            return FullName;
        }
    }
}
