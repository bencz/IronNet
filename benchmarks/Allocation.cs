using System;

// Small object allocation, a linked list kept alive, and boxing.
class Node
{
    public int Value;
    public Node Next;

    public Node(int value, Node next)
    {
        Value = value;
        Next = next;
    }
}

class Allocation
{
    static void Main(string[] args)
    {
        int scale = args.Length > 0 ? int.Parse(args[0]) : 1;
        int n = 300000 * scale;
        long sum = 0;
        Node head = null;
        for (int i = 0; i < n; i++)
        {
            Node node = new Node(i, null);
            sum += node.Value;
            if ((i & 1023) == 0)
            {
                head = new Node(i, head);
            }
        }
        for (Node node = head; node != null; node = node.Next)
        {
            sum += node.Value;
        }
        Console.WriteLine("objects " + sum);
        object boxed = null;
        sum = 0;
        for (int i = 0; i < n; i++)
        {
            boxed = i;
            sum += (int)boxed;
            if (boxed is string)
            {
                sum--;
            }
        }
        Console.WriteLine("boxing " + sum);
    }
}
