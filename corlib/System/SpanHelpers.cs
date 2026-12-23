using System.Runtime.CompilerServices;

namespace System
{
    // Loops over raw UTF-16 and byte memory, run natively (src/corlib/string.c): the interpreter pays per instruction,
    // so the corlib keeps bulk copies and searches out of managed loops. Callers validate pointers and lengths.
    internal static unsafe class SpanHelpers
    {
        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern void Memmove(byte* destination, byte* source, long byteCount);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern void Fill(char* destination, char value, int count);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern int IndexOfChar(char* searchSpace, char value, int length);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern int LastIndexOfChar(char* searchSpace, char value, int length);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern int IndexOfAnyChar(char* searchSpace, int length, char* values, int valuesLength);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern int LastIndexOfAnyChar(char* searchSpace, int length, char* values, int valuesLength);

        // Ordinal search; an empty value is found at 0 (IndexOfSequence) and at length (LastIndexOfSequence).
        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern int IndexOfSequence(char* searchSpace, int length, char* value, int valueLength);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern int LastIndexOfSequence(char* searchSpace, int length, char* value, int valueLength);

        // The difference of the first differing code units, else of the lengths.
        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern int SequenceCompareTo(char* first, int firstLength, char* second, int secondLength);

        // The ASCII fast paths of the invariant ignore-case operations (Globalization/Ordinal.cs); each stops at the first
        // code unit outside ASCII. EqualsIgnoreCaseAsciiPrefix: the count of leading positions where both are ASCII and
        // equal ignoring case.
        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern int EqualsIgnoreCaseAsciiPrefix(char* first, char* second, int length);

        // The index of the first code unit that is not ASCII or that the case mapping changes, else length.
        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern int IndexOfAsciiCaseChange(char* source, int length, bool toUpper);

        // Writes the case mapping of the leading ASCII code units of source to destination; the count written.
        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern int ChangeCaseAscii(char* source, char* destination, int length, bool toUpper);

        // Marvin32 (as .NET's string hashing) of the code units, keyed with seed.
        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern int ComputeHash(char* data, int length, ulong seed);

        internal static void CopyChars(char* destination, char* source, int count)
        {
            Memmove((byte*)destination, (byte*)source, (long)count * sizeof(char));
        }
    }
}
