# ApiAudit

Inventories the public and protected types and signatures declared by two assemblies with
`System.Reflection.Metadata`, without loading or running the inspected assemblies. It runs on the .NET 8 SDK or later
and needs no external package. The CoreLib it audits is IronNet's own corlib.

## Fixed reference

Use the official `NETStandard.Library` 2.0.3 package:

https://api.nuget.org/v3-flatcontainer/netstandard.library/2.0.3/netstandard.library.2.0.3.nupkg

SHA-256 of the package used for this inventory: `3EB87644F79BCFFB3C0331DBDAC3C7837265F2CDF58A7BFD93E431776F77C9BA`.
Extract `build/netstandard2.0/ref/netstandard.dll`. Do not substitute the netstandard.dll facade of a runtime or the 2.1
reference.

## Running

```sh
cmake --preset default && cmake --build build/default
dotnet run --project tools/ApiAudit -- <reference/netstandard.dll> build/default/managed/corlib.dll build/conformance/netstandard2.0
```

Outputs: `summary.md` (totals and namespaces, copied to `docs/API-INVENTORY.md`) and `api-gaps.json` (every missing
type and signature, with the SHA-256 hashes of the inputs). Exit code 0 means the inventory was produced, not that the
CoreLib conforms. Inputs without visible TypeDefs are rejected so that empty facades are never compared.

The self-check compares the reference with itself: it must find 2,417 types and 32,559 signatures and no differences.

Swapping the two assembly arguments lists what the corlib declares beyond the reference (members of newer .NET
versions, or surface that does not belong to the contract).

## Scope of the comparison

- Methods, constructors, fields, properties and events are included; accessors also appear as methods.
- Return types, parameters, genericity, instance or static, arrays, pointers, byrefs, modifiers and calling
  conventions are distinguished.
- Nested types are identified by the full chain of their enclosing types.
- Declared members are compared without expanding inheritance. The presence of a type name does not validate its
  attributes, base type or interfaces.
- Constraints, constants and default values, attributes, behavior, ABI and binding between assemblies are not checked.
- Names are normalized between the reference and the corlib, ignoring assembly identity for this inventory only; the
  VM still has to honor that identity.
- The counts are not a percentage of .NET Standard conformance.

## Behavior comparison

`tools/ConformanceHost` runs an example on the installed .NET:

```sh
dotnet run --project tools/ConformanceHost
dotnet run --project tools/ConformanceHost -p:TestSource=../../examples/EnumeratorContractTest.cs
```

The default example is SynchronizationContextTest; compare its output with the same source run on IronNet. The
expected outputs of the examples under `examples/expected` are generated from real .NET by the
`iron_reference_outputs` target (see `docs/testing.md`).

To check contract binding, also compile examples with csc using only `-nostdlib -reference:<reference/netstandard.dll>`
and run them on IronNet with our corlib. That binary test differs from recompiling the example against the signatures
the corlib itself offers.

## Third-party notices

```sh
dotnet run --project tools/ApiAudit -- --notices .
```

Rewrites the file list of the dotnet/runtime section of `THIRD-PARTY-NOTICES.md` (the bullet lines after the paragraph
that starts with "Files of the managed corlib") with every `corlib/**/*.cs` file that contains the "Licensed to the
.NET Foundation" header, ordered by lowercase path, and prints how many it listed. The rest of the file is kept as it
is. Run it after a change that imports a file from dotnet/runtime or removes one.
