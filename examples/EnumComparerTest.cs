using System;
using System.Collections.Generic;
using System.Linq;

// The default comparers of enums and strings against .NET: ordering through the underlying type (sorts, binary
// search, LINQ, sorted collections), the Compare results of byte and short enums, the comparer types and the hash
// codes of enums over every underlying type.
class EnumComparerTest
{
    enum Color { Red = 3, Green = 1, Blue = 2 }
    enum E8 : byte { A = 1, B = 200 }
    enum SH : short { Neg = -3, Pos = 4 }
    enum SB : sbyte { N = -3, M = sbyte.MinValue }
    enum L : long { N = -3, Big = long.MinValue }
    enum UL : ulong { Big = ulong.MaxValue }
    enum US : ushort { X = 65000 }
    enum UI : uint { X = uint.MaxValue }

    static void Main()
    {
        List<Color> list = new List<Color> { Color.Red, Color.Green, Color.Blue };
        list.Sort();
        Console.WriteLine(string.Join(",", list));

        Color[] array = { Color.Red, Color.Green, Color.Blue };
        Array.Sort(array);
        Console.WriteLine(string.Join(",", array) + " " + Array.BinarySearch(array, Color.Blue));
        Console.WriteLine(string.Join(",", new[] { Color.Red, Color.Green }.OrderBy(c => c)) + " " + new[] { Color.Red, Color.Green }.Max() + " " +
                          string.Join(",", new SortedSet<Color>(array)) + " " + new SortedDictionary<Color, int> { { Color.Red, 1 }, { Color.Blue, 2 } }.First().Key);

        Console.WriteLine(Comparer<Color>.Default.Compare(Color.Red, Color.Green) + " " + Comparer<E8>.Default.Compare(E8.B, E8.A) + " " + Comparer<SH>.Default.Compare(SH.Neg, SH.Pos));
        Console.WriteLine(Comparer<Color>.Default.GetType().Name + " " + EqualityComparer<Color>.Default.GetType().Name + " " + EqualityComparer<string>.Default.GetType().Name + " " +
                          EqualityComparer<Color?>.Default.GetType().Name);
        Console.WriteLine(EqualityComparer<Color>.Default.Equals(Color.Red, (Color)3) + " " + EqualityComparer<SH>.Default.GetHashCode(SH.Neg) + " " + SH.Neg.GetHashCode() + " " +
                          ((object)E8.B).GetHashCode());
        Console.WriteLine(EqualityComparer<string>.Default.Equals("a", "a") + " " + EqualityComparer<string>.Default.Equals(EqualityComparer<string>.Default) + " " +
                          Comparer<Color>.Default.Equals(Comparer<Color>.Default) + " " + Comparer<Color?>.Default.Compare(Color.Red, null));
        Console.WriteLine(SB.N.GetHashCode() + " " + SB.M.GetHashCode() + " " + L.N.GetHashCode() + " " + L.Big.GetHashCode() + " " + UL.Big.GetHashCode() + " " + US.X.GetHashCode() + " " +
                          UI.X.GetHashCode() + " " + ((object)SB.N).GetHashCode() + " " + ((Enum)SH.Neg).GetHashCode() + " " + EqualityComparer<SB>.Default.GetHashCode(SB.M));
    }
}
