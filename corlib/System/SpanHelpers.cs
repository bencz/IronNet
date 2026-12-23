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

        // Marvin32 (as .NET's string hashing) of the code units, keyed with seed.
        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern int ComputeHash(char* data, int length, ulong seed);

        internal static void CopyChars(char* destination, char* source, int count)
        {
            Memmove((byte*)destination, (byte*)source, (long)count * sizeof(char));
        }
    }
}
