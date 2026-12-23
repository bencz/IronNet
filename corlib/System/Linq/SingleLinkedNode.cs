// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Linq/src/System/Linq/SingleLinkedNode.cs

using System.Diagnostics;

namespace System.Linq
{
    internal sealed class SingleLinkedNode<TSource>
    {
        public SingleLinkedNode(TSource item)
        {
            Item = item;
        }

        private SingleLinkedNode(SingleLinkedNode<TSource> linked, TSource item)
        {
            Debug.Assert(linked is not null);
            Linked = linked;
            Item = item;
        }

        public TSource Item { get; }

        public SingleLinkedNode<TSource> Linked { get; }

        public SingleLinkedNode<TSource> Add(TSource item) => new SingleLinkedNode<TSource>(this, item);

        public int GetCount()
        {
            int count = 0;
            for (SingleLinkedNode<TSource> node = this; node is not null; node = node.Linked)
            {
                count++;
            }

            return count;
        }

        public SingleLinkedNode<TSource> GetNode(int index)
        {
            Debug.Assert(index >= 0 && index < GetCount());

            SingleLinkedNode<TSource> node = this;
            for (; index > 0; index--)
            {
                node = node.Linked;
                Debug.Assert(node is not null);
            }

            return node;
        }

        public TSource[] ToArray(int count)
        {
            Debug.Assert(count == GetCount());

            TSource[] array = new TSource[count];
            FillReversed(array);
            return array;
        }

        public void Fill(ArrayView<TSource> span)
        {
            int index = 0;
            for (SingleLinkedNode<TSource> node = this; node is not null; node = node.Linked)
            {
                span[index] = node.Item;
                index++;
            }
        }

        public void FillReversed(ArrayView<TSource> span)
        {
            int index = span.Length;
            for (SingleLinkedNode<TSource> node = this; node is not null; node = node.Linked)
            {
                --index;
                span[index] = node.Item;
            }
        }
    }
}
