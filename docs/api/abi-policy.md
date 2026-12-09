# ABI and API versioning policy

This policy defines the compatibility target for the first stable release. The current `0.1.0` API is pre-stable and may change without compatibility guarantees. The stable contract begins with `1.0.0`.

## Stable shared-library boundary

The binary ABI applies to the exported C API in `memguard/memguard.h` for `memguard::shared` and its platform shared library. It includes exported function names and calling convention, fixed-width public scalar types and enum values, opaque-handle ownership, allocation lifecycle, and documented status behavior. Public structs are avoided so internal layouts can evolve. Existing enum values and function meanings must never be repurposed.

Within a major version, additive C functions and constants are allowed when they preserve existing behavior and ownership rules. Removing or changing an exported function, changing an existing numeric enum value, or changing a documented behavior incompatibly requires a new major version. A deprecated C function remains available through the major version in which it is deprecated and can be removed only in the next major release. Deprecated functions are documented in the public header and release notes.

Shared-library ABI compatibility is checked against the previous stable major release on every release candidate. Linux ELF and Windows DLL builds verify the exact exported C symbol allowlist in CI, and the Windows calling-convention fixture checks callers built with a non-default convention. These checks protect the current export boundary; they do not by themselves prove type or behavioral compatibility. At the first stable release, establish the `1.x` ABI baseline from the release package and retain the comparison artifact with release records. A package version compatibility check or an unchanged SONAME alone does not prove ABI compatibility.

Before v1.0, CI also compares public function declarations with the editable [`v0.1 pre-stable snapshot`](../../tests/abi/c_api_v0.1.snapshot). This catches accidental signature drift during development, but the snapshot is not a compatibility promise and is not a substitute for generating the stable baseline from the v1.0 release package.

## C++ and static library boundary

`memguard/memguard.hpp` is a header-only source API layered on the C ABI. It follows source compatibility within a major version, but does not promise a cross-compiler or cross-standard-library C++ binary ABI. Consumers compile the adapter with their own C++20 compiler and standard library. The static `memguard::core` target is a link-time integration option, not a separately stable binary ABI; rebuild consumers when changing memguard versions.

On Windows, the supported C ABI is independent of the caller's default calling convention because declarations use `MG_CALL`. Allocation and release must still use memguard's matching API. C++ standard-library objects must not cross independently built CRT or toolchain boundaries. Supported compiler, CRT, and operating-system combinations are limited to environments listed in the [validated platform matrix](../platform/support-matrix.md); an unlisted combination is unverified.

## Versioning and release checks

- Use semantic versioning for the stable C ABI: compatible additions increment the minor version; incompatible ABI changes increment the major version.
- Set the shared-library major ABI identifier to the stable major version when `1.0.0` is released; keep it unchanged for compatible `1.x` updates.
- Compare each release candidate's exported C ABI with the previous stable major baseline, and review all public header changes for type, ownership, calling-convention, and behavior changes.
- Build and run the public C and C++ consumer fixtures with every toolchain in the validated support matrix.
- Treat C++ source compatibility and the C shared-library binary ABI as separate promises in release notes.

This project is currently pre-1.0. The policy describes the target for the first stable release; it does not claim that the present API has already reached that stability level.
