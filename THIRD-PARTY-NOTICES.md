# Third-party notices

IronNet includes code copied or translated from the projects below. Each such file keeps the original license header
and names its origin (repository, tag, path) in a comment below it.

## dotnet/runtime

Source: https://github.com/dotnet/runtime, tag `v10.0.0`. License: MIT, reproduced below.

Files of the managed corlib that contain code or data from it (each file names its exact source path):

- `corlib/System/ApplicationException.cs`
- `corlib/System/ArgumentException.cs`
- `corlib/System/ArgumentNullException.cs`
- `corlib/System/ArgumentOutOfRangeException.cs`
- `corlib/System/ArithmeticException.cs`
- `corlib/System/Array.Enumerators.cs`
- `corlib/System/Array.Members.cs`
- `corlib/System/ArrayTypeMismatchException.cs`
- `corlib/System/AsyncCallback.cs`
- `corlib/System/Base64FormattingOptions.cs`
- `corlib/System/BitConverter.cs`
- `corlib/System/Boolean.cs`
- `corlib/System/Byte.cs`
- `corlib/System/Char.cs`
- `corlib/System/CharEnumerator.cs`
- `corlib/System/CLSCompliantAttribute.cs`
- `corlib/System/Collections/ArrayList.cs`
- `corlib/System/Collections/BitArray.cs`
- `corlib/System/Collections/CaseInsensitiveComparer.cs`
- `corlib/System/Collections/CaseInsensitiveHashCodeProvider.cs`
- `corlib/System/Collections/CollectionBase.cs`
- `corlib/System/Collections/CollectionThrowHelper.cs`
- `corlib/System/Collections/Comparer.cs`
- `corlib/System/Collections/CompatibleComparer.cs`
- `corlib/System/Collections/DictionaryBase.cs`
- `corlib/System/Collections/Generic/ArraySortHelper.cs`
- `corlib/System/Collections/Generic/BitHelper.cs`
- `corlib/System/Collections/Generic/Comparer.cs`
- `corlib/System/Collections/Generic/ComparerHelpers.cs`
- `corlib/System/Collections/Generic/Dictionary.cs`
- `corlib/System/Collections/Generic/EnumComparer.cs`
- `corlib/System/Collections/Generic/EnumEqualityComparer.cs`
- `corlib/System/Collections/Generic/EnumerableHelpers.cs`
- `corlib/System/Collections/Generic/EqualityComparer.cs`
- `corlib/System/Collections/Generic/GenericArraySortHelper.cs`
- `corlib/System/Collections/Generic/GenericComparer.cs`
- `corlib/System/Collections/Generic/GenericEqualityComparer.cs`
- `corlib/System/Collections/Generic/HashSet.cs`
- `corlib/System/Collections/Generic/HashSetEqualityComparer.cs`
- `corlib/System/Collections/Generic/KeyNotFoundException.cs`
- `corlib/System/Collections/Generic/LinkedList.cs`
- `corlib/System/Collections/Generic/LinkedListNode.cs`
- `corlib/System/Collections/Generic/List.cs`
- `corlib/System/Collections/Generic/NullableComparer.cs`
- `corlib/System/Collections/Generic/NullableEqualityComparer.cs`
- `corlib/System/Collections/Generic/ObjectComparer.cs`
- `corlib/System/Collections/Generic/ObjectEqualityComparer.cs`
- `corlib/System/Collections/Generic/Queue.cs`
- `corlib/System/Collections/Generic/SortedDictionary.cs`
- `corlib/System/Collections/Generic/SortedList.cs`
- `corlib/System/Collections/Generic/SortedSet.cs`
- `corlib/System/Collections/Generic/SortedSet.TreeSubSet.cs`
- `corlib/System/Collections/Generic/SortedSetEqualityComparer.cs`
- `corlib/System/Collections/Generic/Stack.cs`
- `corlib/System/Collections/Generic/StringEqualityComparer.cs`
- `corlib/System/Collections/HashHelpers.cs`
- `corlib/System/Collections/Hashtable.cs`
- `corlib/System/Collections/IHashCodeProvider.cs`
- `corlib/System/Collections/IStructuralComparable.cs`
- `corlib/System/Collections/IStructuralEquatable.cs`
- `corlib/System/Collections/ListDictionaryInternal.cs`
- `corlib/System/Collections/ObjectModel/Collection.cs`
- `corlib/System/Collections/ObjectModel/CollectionHelpers.cs`
- `corlib/System/Collections/ObjectModel/KeyedCollection.cs`
- `corlib/System/Collections/ObjectModel/ObservableCollection.cs`
- `corlib/System/Collections/ObjectModel/ReadOnlyCollection.cs`
- `corlib/System/Collections/ObjectModel/ReadOnlyDictionary.cs`
- `corlib/System/Collections/ObjectModel/ReadOnlyObservableCollection.cs`
- `corlib/System/Collections/Queue.cs`
- `corlib/System/Collections/ReadOnlyCollectionBase.cs`
- `corlib/System/Collections/SortedList.cs`
- `corlib/System/Collections/Specialized/CollectionsUtil.cs`
- `corlib/System/Collections/Specialized/INotifyCollectionChanged.cs`
- `corlib/System/Collections/Specialized/NotifyCollectionChangedAction.cs`
- `corlib/System/Collections/Specialized/NotifyCollectionChangedEventArgs.cs`
- `corlib/System/Collections/Specialized/NotifyCollectionChangedEventHandler.cs`
- `corlib/System/Collections/Stack.cs`
- `corlib/System/Collections/StructuralComparisons.cs`
- `corlib/System/ComponentModel/EditorBrowsableAttribute.cs`
- `corlib/System/ComponentModel/EditorBrowsableState.cs`
- `corlib/System/ComponentModel/INotifyPropertyChanged.cs`
- `corlib/System/ComponentModel/INotifyPropertyChanging.cs`
- `corlib/System/ComponentModel/PropertyChangedEventArgs.cs`
- `corlib/System/ComponentModel/PropertyChangedEventHandler.cs`
- `corlib/System/ComponentModel/PropertyChangingEventArgs.cs`
- `corlib/System/ComponentModel/PropertyChangingEventHandler.cs`
- `corlib/System/Configuration/Assemblies/AssemblyHashAlgorithm.cs`
- `corlib/System/Configuration/Assemblies/AssemblyVersionCompatibility.cs`
- `corlib/System/Console.cs`
- `corlib/System/Convert.cs`
- `corlib/System/CultureAwareComparer.cs`
- `corlib/System/DateTime.cs`
- `corlib/System/DateTimeFormat.cs`
- `corlib/System/DateTimeOffset.cs`
- `corlib/System/DBNull.cs`
- `corlib/System/Decimal.cs`
- `corlib/System/Decimal.DecCalc.cs`
- `corlib/System/Delegate.cs`
- `corlib/System/Diagnostics/Debug.cs`
- `corlib/System/Diagnostics/DebugProvider.cs`
- `corlib/System/DivideByZeroException.cs`
- `corlib/System/Double.cs`
- `corlib/System/Enum.cs`
- `corlib/System/Exception.cs`
- `corlib/System/FieldAccessException.cs`
- `corlib/System/FormatException.cs`
- `corlib/System/FormattableString.cs`
- `corlib/System/GC.cs`
- `corlib/System/GCCollectionMode.cs`
- `corlib/System/Globalization/CharUnicodeInfo.cs`
- `corlib/System/Globalization/CharUnicodeInfoData.cs`
- `corlib/System/Globalization/CompareInfo.cs`
- `corlib/System/Globalization/CompareOptions.cs`
- `corlib/System/Globalization/CultureInfo.cs`
- `corlib/System/Globalization/CultureNotFoundException.cs`
- `corlib/System/Globalization/DateTimeFormatInfo.cs`
- `corlib/System/Globalization/DigitShapes.cs`
- `corlib/System/Globalization/NumberFormatInfo.cs`
- `corlib/System/Globalization/NumberStyles.cs`
- `corlib/System/Globalization/Ordinal.cs`
- `corlib/System/Globalization/TextInfo.cs`
- `corlib/System/Globalization/TimeSpanFormat.cs`
- `corlib/System/Globalization/UnicodeCategory.cs`
- `corlib/System/Guid.cs`
- `corlib/System/HashCode.cs`
- `corlib/System/HResults.cs`
- `corlib/System/IAsyncResult.cs`
- `corlib/System/IConvertible.cs`
- `corlib/System/IndexOutOfRangeException.cs`
- `corlib/System/InsufficientExecutionStackException.cs`
- `corlib/System/Int16.cs`
- `corlib/System/Int32.cs`
- `corlib/System/Int64.cs`
- `corlib/System/IntPtr.cs`
- `corlib/System/InvalidCastException.cs`
- `corlib/System/InvalidOperationException.cs`
- `corlib/System/InvalidProgramException.cs`
- `corlib/System/IO/FileLoadException.cs`
- `corlib/System/IO/FileNotFoundException.cs`
- `corlib/System/IO/IOException.cs`
- `corlib/System/IO/StringReader.cs`
- `corlib/System/IO/StringWriter.cs`
- `corlib/System/IO/TextReader.cs`
- `corlib/System/IO/TextWriter.cs`
- `corlib/System/Lazy.cs`
- `corlib/System/LazyOfTTMetadata.cs`
- `corlib/System/Linq/Aggregate.cs`
- `corlib/System/Linq/AnyAll.cs`
- `corlib/System/Linq/AppendPrepend.cs`
- `corlib/System/Linq/AppendPrepend.SpeedOpt.cs`
- `corlib/System/Linq/Average.cs`
- `corlib/System/Linq/Cast.cs`
- `corlib/System/Linq/Cast.SpeedOpt.cs`
- `corlib/System/Linq/Concat.cs`
- `corlib/System/Linq/Concat.SpeedOpt.cs`
- `corlib/System/Linq/Contains.cs`
- `corlib/System/Linq/Count.cs`
- `corlib/System/Linq/DefaultIfEmpty.cs`
- `corlib/System/Linq/DefaultIfEmpty.SpeedOpt.cs`
- `corlib/System/Linq/Distinct.cs`
- `corlib/System/Linq/Distinct.SpeedOpt.cs`
- `corlib/System/Linq/ElementAt.cs`
- `corlib/System/Linq/Enumerable.cs`
- `corlib/System/Linq/Except.cs`
- `corlib/System/Linq/First.cs`
- `corlib/System/Linq/Grouping.cs`
- `corlib/System/Linq/Grouping.SpeedOpt.cs`
- `corlib/System/Linq/GroupJoin.cs`
- `corlib/System/Linq/IGrouping.cs`
- `corlib/System/Linq/ILookup.cs`
- `corlib/System/Linq/Intersect.cs`
- `corlib/System/Linq/IOrderedEnumerable.cs`
- `corlib/System/Linq/Iterator.cs`
- `corlib/System/Linq/Iterator.SpeedOpt.cs`
- `corlib/System/Linq/Join.cs`
- `corlib/System/Linq/Last.cs`
- `corlib/System/Linq/Lookup.cs`
- `corlib/System/Linq/Lookup.SpeedOpt.cs`
- `corlib/System/Linq/Max.cs`
- `corlib/System/Linq/Min.cs`
- `corlib/System/Linq/OfType.cs`
- `corlib/System/Linq/OfType.SpeedOpt.cs`
- `corlib/System/Linq/OrderBy.cs`
- `corlib/System/Linq/OrderedEnumerable.cs`
- `corlib/System/Linq/OrderedEnumerable.SpeedOpt.cs`
- `corlib/System/Linq/PartialArrayEnumerator.cs`
- `corlib/System/Linq/Range.cs`
- `corlib/System/Linq/Range.SpeedOpt.cs`
- `corlib/System/Linq/Repeat.cs`
- `corlib/System/Linq/Repeat.SpeedOpt.cs`
- `corlib/System/Linq/Reverse.cs`
- `corlib/System/Linq/Reverse.SpeedOpt.cs`
- `corlib/System/Linq/Select.cs`
- `corlib/System/Linq/Select.SpeedOpt.cs`
- `corlib/System/Linq/SelectMany.cs`
- `corlib/System/Linq/SelectMany.SpeedOpt.cs`
- `corlib/System/Linq/SequenceEqual.cs`
- `corlib/System/Linq/Single.cs`
- `corlib/System/Linq/SingleLinkedNode.cs`
- `corlib/System/Linq/Skip.cs`
- `corlib/System/Linq/Skip.SpeedOpt.cs`
- `corlib/System/Linq/SkipTake.SpeedOpt.cs`
- `corlib/System/Linq/Sum.cs`
- `corlib/System/Linq/Take.cs`
- `corlib/System/Linq/Take.SpeedOpt.cs`
- `corlib/System/Linq/ThrowHelper.cs`
- `corlib/System/Linq/ToCollection.cs`
- `corlib/System/Linq/ToLookup.cs`
- `corlib/System/Linq/Union.cs`
- `corlib/System/Linq/Union.SpeedOpt.cs`
- `corlib/System/Linq/Utilities.cs`
- `corlib/System/Linq/Where.cs`
- `corlib/System/Linq/Where.SpeedOpt.cs`
- `corlib/System/Linq/Zip.cs`
- `corlib/System/MarshalByRefObject.cs`
- `corlib/System/Marvin.cs`
- `corlib/System/Math.cs`
- `corlib/System/MemberAccessException.cs`
- `corlib/System/MethodAccessException.cs`
- `corlib/System/MidpointRounding.cs`
- `corlib/System/MissingFieldException.cs`
- `corlib/System/MissingMemberException.cs`
- `corlib/System/MissingMethodException.cs`
- `corlib/System/MulticastDelegate.cs`
- `corlib/System/MulticastNotSupportedException.cs`
- `corlib/System/NotImplementedException.cs`
- `corlib/System/NotSupportedException.cs`
- `corlib/System/Nullable.cs`
- `corlib/System/NullReferenceException.cs`
- `corlib/System/Number.Formatting.Common.cs`
- `corlib/System/Number.Formatting.cs`
- `corlib/System/Number.NumberBuffer.cs`
- `corlib/System/Number.Parsing.Common.cs`
- `corlib/System/Number.Parsing.cs`
- `corlib/System/ObjectDisposedException.cs`
- `corlib/System/OperationCanceledException.cs`
- `corlib/System/OrdinalComparer.cs`
- `corlib/System/OutOfMemoryException.cs`
- `corlib/System/OverflowException.cs`
- `corlib/System/ParseNumbers.cs`
- `corlib/System/PlatformNotSupportedException.cs`
- `corlib/System/Random.cs`
- `corlib/System/RankException.cs`
- `corlib/System/Reflection/AmbiguousMatchException.cs`
- `corlib/System/Reflection/AssemblyContentType.cs`
- `corlib/System/Reflection/AssemblyName.cs`
- `corlib/System/Reflection/AssemblyNameFlags.cs`
- `corlib/System/Reflection/AssemblyNameFormatter.cs`
- `corlib/System/Reflection/AssemblyNameHelpers.cs`
- `corlib/System/Reflection/AssemblyNameParser.cs`
- `corlib/System/Reflection/InvokeUtils.cs`
- `corlib/System/Reflection/ProcessorArchitecture.cs`
- `corlib/System/Reflection/TargetException.cs`
- `corlib/System/Reflection/TargetInvocationException.cs`
- `corlib/System/Reflection/TargetParameterCountException.cs`
- `corlib/System/Runtime/CompilerServices/AsyncStateMachineBox.cs`
- `corlib/System/Runtime/CompilerServices/AsyncTaskMethodBuilder.cs`
- `corlib/System/Runtime/CompilerServices/AsyncTaskMethodBuilderOfTResult.cs`
- `corlib/System/Runtime/CompilerServices/DecimalConstantAttribute.cs`
- `corlib/System/Runtime/CompilerServices/FormattableStringFactory.cs`
- `corlib/System/Runtime/CompilerServices/ITuple.cs`
- `corlib/System/Runtime/CompilerServices/TupleElementNamesAttribute.cs`
- `corlib/System/Runtime/ExceptionServices/ExceptionDispatchInfo.cs`
- `corlib/System/Runtime/InteropServices/GCHandle.cs`
- `corlib/System/Runtime/InteropServices/GCHandleType.cs`
- `corlib/System/Runtime/InteropServices/Marshal.cs`
- `corlib/System/SByte.cs`
- `corlib/System/Security/SecurityException.cs`
- `corlib/System/Single.cs`
- `corlib/System/SR.cs`
- `corlib/System/StackOverflowException.cs`
- `corlib/System/String.Comparison.cs`
- `corlib/System/String.cs`
- `corlib/System/String.Manipulation.cs`
- `corlib/System/String.Searching.cs`
- `corlib/System/StringComparer.cs`
- `corlib/System/SystemException.cs`
- `corlib/System/Text/ASCIIEncoding.cs`
- `corlib/System/Text/Decoder.cs`
- `corlib/System/Text/DecoderFallbackException.cs`
- `corlib/System/Text/Encoder.cs`
- `corlib/System/Text/EncoderFallbackException.cs`
- `corlib/System/Text/Encoding.cs`
- `corlib/System/Text/Latin1BestFit.cs`
- `corlib/System/Text/Latin1Encoding.cs`
- `corlib/System/Text/StringBuilder.cs`
- `corlib/System/Text/UnicodeEncoding.cs`
- `corlib/System/Text/UTF32Encoding.cs`
- `corlib/System/Text/UTF8Encoding.cs`
- `corlib/System/Threading/AsyncLocal.cs`
- `corlib/System/Threading/ExecutionContext.cs`
- `corlib/System/Threading/LazyThreadSafetyMode.cs`
- `corlib/System/Threading/SemaphoreFullException.cs`
- `corlib/System/Threading/SemaphoreSlim.cs`
- `corlib/System/Threading/SynchronizationLockException.cs`
- `corlib/System/Threading/Tasks/InternalTaskOptions.cs`
- `corlib/System/Threading/Tasks/SynchronizationContextTaskScheduler.cs`
- `corlib/System/Threading/Tasks/Task.cs`
- `corlib/System/Threading/Tasks/TaskCache.cs`
- `corlib/System/Threading/Tasks/TaskCanceledException.cs`
- `corlib/System/Threading/Tasks/TaskCompletionSource.cs`
- `corlib/System/Threading/Tasks/TaskContinuation.cs`
- `corlib/System/Threading/Tasks/TaskContinuationOptions.cs`
- `corlib/System/Threading/Tasks/TaskExceptionHolder.cs`
- `corlib/System/Threading/Tasks/TaskExtensions.cs`
- `corlib/System/Threading/Tasks/TaskFactory.cs`
- `corlib/System/Threading/Tasks/TaskFactoryOfTResult.cs`
- `corlib/System/Threading/Tasks/TaskOfTResult.cs`
- `corlib/System/Threading/Tasks/TaskScheduler.cs`
- `corlib/System/Threading/Tasks/TaskSchedulerException.cs`
- `corlib/System/Threading/Tasks/ThreadPoolTaskScheduler.cs`
- `corlib/System/Threading/Tasks/UnobservedTaskExceptionEventArgs.cs`
- `corlib/System/Threading/Thread.cs`
- `corlib/System/Threading/ThreadStateException.cs`
- `corlib/System/Threading/Timeout.cs`
- `corlib/System/Threading/TimeoutHelper.cs`
- `corlib/System/Threading/Timer.cs`
- `corlib/System/ThreadStaticAttribute.cs`
- `corlib/System/ThrowHelper.cs`
- `corlib/System/TimeoutException.cs`
- `corlib/System/TimeSpan.cs`
- `corlib/System/Tuple.cs`
- `corlib/System/TupleExtensions.cs`
- `corlib/System/TypeCode.cs`
- `corlib/System/UInt16.cs`
- `corlib/System/UInt32.cs`
- `corlib/System/UInt64.cs`
- `corlib/System/UIntPtr.cs`
- `corlib/System/UnauthorizedAccessException.cs`
- `corlib/System/ValueTuple.cs`
- `corlib/System/Version.cs`
- `corlib/System/WeakReference.cs`
- `corlib/System/WeakReference.T.cs`

Files of the native corlib that contain code translated from it (each names its source path at the translated code):

- `src/corlib/string.c`

```
The MIT License (MIT)

Copyright (c) .NET Foundation and Contributors

All rights reserved.

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

## Code that dotnet/runtime takes from other projects

Some imported dotnet/runtime files contain code or data that dotnet/runtime itself takes from the projects below.
Their notices are reproduced as dotnet/runtime's `THIRD-PARTY-NOTICES.TXT` (tag `v10.0.0`) gives them.

### xxHash

Used by `corlib/System/HashCode.cs` (xxHash32).

```
xxHash - Extremely Fast Hash algorithm
Header File
Copyright (C) 2012-2021 Yann Collet

BSD 2-Clause License (https://www.opensource.org/licenses/bsd-license.php)

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are
met:

   * Redistributions of source code must retain the above copyright
     notice, this list of conditions and the following disclaimer.
   * Redistributions in binary form must reproduce the above
     copyright notice, this list of conditions and the following disclaimer
     in the documentation and/or other materials provided with the
     distribution.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
"AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

You can contact the author at:
  - xxHash homepage: https://www.xxhash.com
  - xxHash source repository: https://github.com/Cyan4973/xxHash
```

### Unicode data

Used by `corlib/System/Globalization/CharUnicodeInfoData.cs` (tables generated from the Unicode Character Database).

```
https://www.unicode.org/license.html

Copyright © 1991-2024 Unicode, Inc. All rights reserved.
Distributed under the Terms of Use in https://www.unicode.org/copyright.html.

Permission is hereby granted, free of charge, to any person obtaining a
copy of data files and any associated documentation (the "Data Files") or
software and any associated documentation (the "Software") to deal in the
Data Files or Software without restriction, including without limitation
the rights to use, copy, modify, merge, publish, distribute, and/or sell
copies of the Data Files or Software, and to permit persons to whom the
Data Files or Software are furnished to do so, provided that either (a)
this copyright and permission notice appear with all copies of the Data
Files or Software, or (b) this copyright and permission notice appear in
associated Documentation.

THE DATA FILES AND SOFTWARE ARE PROVIDED "AS IS", WITHOUT WARRANTY OF ANY
KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT OF
THIRD PARTY RIGHTS.

IN NO EVENT SHALL THE COPYRIGHT HOLDER OR HOLDERS INCLUDED IN THIS NOTICE
BE LIABLE FOR ANY CLAIM, OR ANY SPECIAL INDIRECT OR CONSEQUENTIAL DAMAGES,
OR ANY DAMAGES WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS,
WHETHER IN AN ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION,
ARISING OUT OF OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THE DATA
FILES OR SOFTWARE.

Except as contained in this notice, the name of a copyright holder shall
not be used in advertising or otherwise to promote the sale, use or other
dealings in these Data Files or Software without prior written
authorization of the copyright holder.
```

### xoshiro RNGs

Used by `corlib/System/Random.cs` (Xoshiro256**).

```
Written in 2018 by David Blackman and Sebastiano Vigna (vigna@acm.org)

To the extent possible under law, the author has dedicated all copyright
and related and neighboring rights to this software to the public domain
worldwide. This software is distributed without any warranty.

See <http://creativecommons.org/publicdomain/zero/1.0/>.
```
