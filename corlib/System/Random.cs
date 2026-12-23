// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Random.cs,
// Random.ImplBase.cs, Random.CompatImpl.cs and Random.Xoshiro256StarStarImpl.cs
// (adapted for IronNet: the array members; the span members, GetItems, Shuffle, GetString, GetHexString and Shared are
// left out, as there is no ThreadStatic storage; a derived type without a seed takes its seed from a Xoshiro
// generator; Xoshiro256** serves every word size).

namespace System
{
    public class Random
    {
        private readonly ImplBase _impl;

        // The seed of derived instances created without one (.NET draws it from Random.Shared).
        private static readonly XoshiroImpl s_seedSource = new XoshiroImpl();

        public Random() =>
            // With no seed specified, if this is the base type, we can implement this however we like.
            // If it's a derived type, for compat we respect the previous implementation, so that overrides
            // are called as they were previously.
            _impl = GetType() == typeof(Random) ? new XoshiroImpl() : new CompatDerivedImpl(this, NextSeed());

        public Random(int Seed) =>
            // With a custom seed, if this is the base Random class, we still need to respect the same algorithm that's been
            // used in the past, but we can do so without having to deal with calling the right overrides in a derived type.
            // If this is a derived type, we need to handle always using the same overrides we've done previously.
            _impl = GetType() == typeof(Random) ? new CompatSeedImpl(Seed) : new CompatDerivedImpl(this, Seed);

        private static int NextSeed()
        {
            lock (s_seedSource)
            {
                return s_seedSource.Next();
            }
        }

        public virtual int Next()
        {
            return _impl.Next();
        }

        public virtual int Next(int maxValue)
        {
            ArgumentOutOfRangeException.ThrowIfNegative(maxValue);

            return _impl.Next(maxValue);
        }

        public virtual int Next(int minValue, int maxValue)
        {
            if (minValue > maxValue)
            {
                ThrowMinMaxValueSwapped();
            }

            return _impl.Next(minValue, maxValue);
        }

        public virtual long NextInt64()
        {
            return _impl.NextInt64();
        }

        public virtual long NextInt64(long maxValue)
        {
            ArgumentOutOfRangeException.ThrowIfNegative(maxValue);

            return _impl.NextInt64(maxValue);
        }

        public virtual long NextInt64(long minValue, long maxValue)
        {
            if (minValue > maxValue)
            {
                ThrowMinMaxValueSwapped();
            }

            return _impl.NextInt64(minValue, maxValue);
        }

        public virtual float NextSingle()
        {
            return _impl.NextSingle();
        }

        public virtual double NextDouble()
        {
            return _impl.NextDouble();
        }

        public virtual void NextBytes(byte[] buffer)
        {
            ArgumentNullException.ThrowIfNull(buffer);

            _impl.NextBytes(buffer);
        }

        // Returns a random floating-point number between 0.0 and 1.0.
        protected virtual double Sample()
        {
            return _impl.Sample();
        }

        private static void ThrowMinMaxValueSwapped() =>
            throw new ArgumentOutOfRangeException("minValue", SR.Format(SR.Argument_MinMaxValue, "minValue", "maxValue"));

        // BitOperations.Log2Ceiling of .NET.
        private static int Log2Ceiling(ulong value)
        {
            int result = 63;
            while (result > 0 && (value >> result) == 0)
            {
                result--;
            }
            if ((value & (value - 1)) != 0)
            {
                result++;
            }
            return result;
        }

        private static ulong RotateLeft(ulong value, int offset) => (value << offset) | (value >> (64 - offset));

        internal abstract class ImplBase
        {
            public abstract double Sample();

            public abstract int Next();

            public abstract int Next(int maxValue);

            public abstract int Next(int minValue, int maxValue);

            public abstract long NextInt64();

            public abstract long NextInt64(long maxValue);

            public abstract long NextInt64(long minValue, long maxValue);

            public abstract float NextSingle();

            public abstract double NextDouble();

            public abstract void NextBytes(byte[] buffer);

            // NextUInt32/64 algorithms based on https://arxiv.org/pdf/1805.10941.pdf and https://github.com/lemire/fastrange.

            internal static uint NextUInt32(uint maxValue, XoshiroImpl xoshiro)
            {
                ulong randomProduct = (ulong)maxValue * xoshiro.NextUInt32();
                uint lowPart = (uint)randomProduct;

                if (lowPart < maxValue)
                {
                    uint remainder = (0u - maxValue) % maxValue;

                    while (lowPart < remainder)
                    {
                        randomProduct = (ulong)maxValue * xoshiro.NextUInt32();
                        lowPart = (uint)randomProduct;
                    }
                }

                return (uint)(randomProduct >> 32);
            }

            internal static ulong NextUInt64(ulong maxValue, XoshiroImpl xoshiro)
            {
                ulong randomProduct = BigMul(maxValue, xoshiro.NextUInt64(), out ulong lowPart);

                if (lowPart < maxValue)
                {
                    ulong remainder = (0ul - maxValue) % maxValue;

                    while (lowPart < remainder)
                    {
                        randomProduct = BigMul(maxValue, xoshiro.NextUInt64(), out lowPart);
                    }
                }

                return randomProduct;
            }

            // Math.BigMul(ulong, ulong, out ulong) of .NET.
            private static ulong BigMul(ulong a, ulong b, out ulong low)
            {
                ulong al = (uint)a;
                ulong ah = a >> 32;
                ulong bl = (uint)b;
                ulong bh = b >> 32;

                ulong mull = al * bl;
                ulong t = ah * bl + (mull >> 32);
                ulong tl = al * bh + (uint)t;

                low = tl << 32 | (uint)mull;
                return ah * bh + (t >> 32) + (tl >> 32);
            }
        }

        private sealed class CompatSeedImpl : ImplBase
        {
            private CompatPrng _prng; // mutable struct; do not make this readonly

            public CompatSeedImpl(int seed) =>
                _prng.EnsureInitialized(seed);

            public override double Sample() => _prng.Sample();

            public override int Next() => _prng.InternalSample();

            // The scaled sample is in [0, int.MaxValue), so the integer part converts exactly.
            public override int Next(int maxValue)
            {
                return (int)(_prng.Sample() * maxValue);
            }

            public override int Next(int minValue, int maxValue)
            {
                long range = (long)maxValue - minValue;
                return range <= int.MaxValue ?
                    (int)(_prng.Sample() * range) + minValue :
                    (int)((long)(_prng.GetSampleForLargeRange() * range) + minValue);
            }

            public override long NextInt64()
            {
                while (true)
                {
                    // Get top 63 bits to get a value in the range [0, long.MaxValue], but try again
                    // if the value is actually long.MaxValue, as the method is defined to return a value
                    // in the range [0, long.MaxValue).
                    ulong result = NextUInt64() >> 1;
                    if (result != long.MaxValue)
                    {
                        return (long)result;
                    }
                }
            }

            public override long NextInt64(long maxValue) => NextInt64(0, maxValue);

            public override long NextInt64(long minValue, long maxValue)
            {
                ulong exclusiveRange = (ulong)(maxValue - minValue);

                if (exclusiveRange > 1)
                {
                    // Narrow down to the smallest range [0, 2^bits] that contains maxValue - minValue
                    // Then repeatedly generate a value in that outer range until we get one within the inner range.
                    int bits = Log2Ceiling(exclusiveRange);
                    while (true)
                    {
                        ulong result = NextUInt64() >> (sizeof(long) * 8 - bits);
                        if (result < exclusiveRange)
                        {
                            return (long)result + minValue;
                        }
                    }
                }

                return minValue;
            }

            private ulong NextUInt64() =>
                 ((ulong)(uint)Next(1 << 22)) |
                (((ulong)(uint)Next(1 << 22)) << 22) |
                (((ulong)(uint)Next(1 << 20)) << 44);

            public override double NextDouble() => _prng.Sample();

            public override float NextSingle()
            {
                while (true)
                {
                    float f = (float)_prng.Sample();
                    if (f < 1.0f) // reject 1.0f, which is rare but possible due to rounding
                    {
                        return f;
                    }
                }
            }

            public override void NextBytes(byte[] buffer) => _prng.NextBytes(buffer);
        }

        // Implementation used for derived types, which calls the parent's overridable members as .NET does.
        private sealed class CompatDerivedImpl : ImplBase
        {
            private readonly Random _parent;
            private readonly int _seed;
            private CompatPrng _prng; // mutable struct; do not make this readonly

            public CompatDerivedImpl(Random parent, int seed)
            {
                _parent = parent;
                _seed = seed;
            }

            public override double Sample()
            {
                _prng.EnsureInitialized(_seed);
                return _prng.Sample();
            }

            public override int Next()
            {
                _prng.EnsureInitialized(_seed);
                return _prng.InternalSample();
            }

            public override int Next(int maxValue)
            {
                _prng.EnsureInitialized(_seed);
                return (int)(_parent.Sample() * maxValue);
            }

            public override int Next(int minValue, int maxValue)
            {
                _prng.EnsureInitialized(_seed);
                long range = (long)maxValue - minValue;
                return range <= int.MaxValue ?
                    (int)(_parent.Sample() * range) + minValue :
                    (int)((long)(_prng.GetSampleForLargeRange() * range) + minValue);
            }

            public override long NextInt64()
            {
                _prng.EnsureInitialized(_seed);
                while (true)
                {
                    // Get top 63 bits to get a value in the range [0, long.MaxValue], but try again
                    // if the value is actually long.MaxValue, as the method is defined to return a value
                    // in the range [0, long.MaxValue).
                    ulong result = NextUInt64() >> 1;
                    if (result != long.MaxValue)
                    {
                        return (long)result;
                    }
                }
            }

            public override long NextInt64(long maxValue) => NextInt64(0, maxValue);

            public override long NextInt64(long minValue, long maxValue)
            {
                ulong exclusiveRange = (ulong)(maxValue - minValue);

                if (exclusiveRange > 1)
                {
                    _prng.EnsureInitialized(_seed);

                    // Narrow down to the smallest range [0, 2^bits] that contains maxValue - minValue
                    // Then repeatedly generate a value in that outer range until we get one within the inner range.
                    int bits = Log2Ceiling(exclusiveRange);
                    while (true)
                    {
                        ulong result = NextUInt64() >> (sizeof(long) * 8 - bits);
                        if (result < exclusiveRange)
                        {
                            return (long)result + minValue;
                        }
                    }
                }

                return minValue;
            }

            private ulong NextUInt64() =>
                 ((ulong)(uint)_parent.Next(1 << 22)) |
                (((ulong)(uint)_parent.Next(1 << 22)) << 22) |
                (((ulong)(uint)_parent.Next(1 << 20)) << 44);

            public override double NextDouble()
            {
                _prng.EnsureInitialized(_seed);
                return _parent.Sample();
            }

            public override float NextSingle()
            {
                _prng.EnsureInitialized(_seed);
                while (true)
                {
                    float f = (float)_parent.Sample();
                    if (f < 1.0f) // reject 1.0f, which is rare but possible due to rounding
                    {
                        return f;
                    }
                }
            }

            public override void NextBytes(byte[] buffer)
            {
                _prng.EnsureInitialized(_seed);
                _prng.NextBytes(buffer);
            }
        }

        // Implements the subtractive generator of Knuth (Numerical Recipes in C, 2nd Ed.) with the seeding of .NET
        // Framework, so a seed gives the sequence every .NET version gives.
        private struct CompatPrng
        {
            private int[] _seedArray;
            private int _inext;
            private int _inextp;

            internal void EnsureInitialized(int seed)
            {
                if (_seedArray is null)
                {
                    Initialize(seed);
                }
            }

            private void Initialize(int seed)
            {
                int[] seedArray = new int[56];

                int subtraction = (seed == int.MinValue) ? int.MaxValue : Math.Abs(seed);
                int mj = 161803398 - subtraction; // magic number based on Phi (golden ratio)
                seedArray[55] = mj;
                int mk = 1;

                int ii = 0;
                for (int i = 1; i < 55; i++)
                {
                    // The range [1..55] is special (Knuth) and so we're wasting the 0'th position.
                    if ((ii += 21) >= 55)
                    {
                        ii -= 55;
                    }

                    seedArray[ii] = mk;
                    mk = mj - mk;
                    if (mk < 0)
                    {
                        mk += int.MaxValue;
                    }

                    mj = seedArray[ii];
                }

                for (int k = 1; k < 5; k++)
                {
                    for (int i = 1; i < 56; i++)
                    {
                        int n = i + 30;
                        if (n >= 55)
                        {
                            n -= 55;
                        }

                        seedArray[i] -= seedArray[1 + n];
                        if (seedArray[i] < 0)
                        {
                            seedArray[i] += int.MaxValue;
                        }
                    }
                }

                _seedArray = seedArray;
                _inext = 0;
                _inextp = 21;
            }

            internal double Sample() =>
                // Including the division at the end gives us significantly improved random number distribution.
                InternalSample() * (1.0 / int.MaxValue);

            internal void NextBytes(byte[] buffer)
            {
                for (int i = 0; i < buffer.Length; i++)
                {
                    buffer[i] = (byte)InternalSample();
                }
            }

            internal int InternalSample()
            {
                int locINext = _inext;
                if (++locINext >= 56)
                {
                    locINext = 1;
                }

                int locINextp = _inextp;
                if (++locINextp >= 56)
                {
                    locINextp = 1;
                }

                int[] seedArray = _seedArray;
                int retVal = seedArray[locINext] - seedArray[locINextp];

                if (retVal == int.MaxValue)
                {
                    retVal--;
                }
                if (retVal < 0)
                {
                    retVal += int.MaxValue;
                }

                seedArray[locINext] = retVal;
                _inext = locINext;
                _inextp = locINextp;

                return retVal;
            }

            internal double GetSampleForLargeRange()
            {
                // The distribution of the double returned by Sample is not good enough for a large range.
                // If we use Sample for a range [int.MinValue..int.MaxValue), we will end up getting even numbers only.
                int result = InternalSample();

                // We can't use addition here: the distribution will be bad if we do that.
                if (InternalSample() % 2 == 0) // decide the sign based on second sample
                {
                    result = -result;
                }

                double d = result;
                d += int.MaxValue - 1; // get a number in range [0..2*int.MaxValue-1)
                d /= 2u * int.MaxValue - 1;
                return d;
            }
        }

        internal sealed class XoshiroImpl : ImplBase
        {
            // NextUInt64 is based on the algorithm from http://prng.di.unimi.it/xoshiro256starstar.c:
            //
            //     Written in 2018 by David Blackman and Sebastiano Vigna (vigna@acm.org)
            //
            //     To the extent possible under law, the author has dedicated all copyright
            //     and related and neighboring rights to this software to the public domain
            //     worldwide. This software is distributed without any warranty.
            //
            //     See <http://creativecommons.org/publicdomain/zero/1.0/>.

            private ulong _s0, _s1, _s2, _s3;

            public unsafe XoshiroImpl()
            {
                ulong* ptr = stackalloc ulong[4];
                do
                {
                    Interop.GetRandomBytes((byte*)ptr, 4 * sizeof(ulong));
                    _s0 = ptr[0];
                    _s1 = ptr[1];
                    _s2 = ptr[2];
                    _s3 = ptr[3];
                }
                while ((_s0 | _s1 | _s2 | _s3) == 0); // at least one value must be non-zero
            }

            internal uint NextUInt32() => (uint)(NextUInt64() >> 32);

            internal ulong NextUInt64()
            {
                ulong s0 = _s0, s1 = _s1, s2 = _s2, s3 = _s3;

                ulong result = RotateLeft(s1 * 5, 7) * 9;
                ulong t = s1 << 17;

                s2 ^= s0;
                s3 ^= s1;
                s1 ^= s2;
                s0 ^= s3;

                s2 ^= t;
                s3 = RotateLeft(s3, 45);

                _s0 = s0;
                _s1 = s1;
                _s2 = s2;
                _s3 = s3;

                return result;
            }

            public override int Next()
            {
                while (true)
                {
                    // Get top 31 bits to get a value in the range [0, int.MaxValue], but try again
                    // if the value is actually int.MaxValue, as the method is defined to return a value
                    // in the range [0, int.MaxValue).
                    ulong result = NextUInt64() >> 33;
                    if (result != int.MaxValue)
                    {
                        return (int)result;
                    }
                }
            }

            public override int Next(int maxValue)
            {
                return (int)NextUInt32((uint)maxValue, this);
            }

            public override int Next(int minValue, int maxValue)
            {
                return (int)NextUInt32((uint)(maxValue - minValue), this) + minValue;
            }

            public override long NextInt64()
            {
                while (true)
                {
                    // Get top 63 bits to get a value in the range [0, long.MaxValue], but try again
                    // if the value is actually long.MaxValue, as the method is defined to return a value
                    // in the range [0, long.MaxValue).
                    ulong result = NextUInt64() >> 1;
                    if (result != long.MaxValue)
                    {
                        return (long)result;
                    }
                }
            }

            public override long NextInt64(long maxValue)
            {
                return (long)NextUInt64((ulong)maxValue, this);
            }

            public override long NextInt64(long minValue, long maxValue)
            {
                return (long)NextUInt64((ulong)(maxValue - minValue), this) + minValue;
            }

            // The bytes of each generated ulong in host order, as .NET's MemoryMarshal.Write stores them.
            public override unsafe void NextBytes(byte[] buffer)
            {
                int index = 0;
                while (index < buffer.Length)
                {
                    ulong next = NextUInt64();
                    byte* bytes = (byte*)&next;
                    for (int i = 0; i < sizeof(ulong) && index < buffer.Length; i++)
                    {
                        buffer[index++] = bytes[i];
                    }
                }
            }

            public override double NextDouble() =>
                // As described in http://prng.di.unimi.it/:
                // "A standard double (64-bit) floating-point number in IEEE floating point format has 52 bits of significand,
                //  plus an implicit bit at the left of the significand. Thus, the representation can actually store numbers with
                //  53 significant binary digits. Because of this fact, in C99 a 64-bit unsigned integer x should be converted to
                //  a 64-bit double using the expression
                //  (x >> 11) * 0x1.0p-53"
                (NextUInt64() >> 11) * (1.0 / (1ul << 53));

            public override float NextSingle() =>
                // Same as above, but with 24 bits instead of 53.
                (NextUInt64() >> 40) * (1.0f / (1u << 24));

            public override double Sample()
            {
                throw new NotSupportedException();
            }
        }
    }
}
