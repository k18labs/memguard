# Validated platform matrix

These are the hosted runner images used for native builds and tests. This table records verified environments; it does not claim compatibility with older operating-system or C runtime versions.

| Operating system and runner | Architecture | Validation |
|---|---|---|
| Ubuntu 24.04 (`ubuntu-24.04`) | x86-64 | Native Debug CI, sanitizer CI, symbolization, Rust integration, Release package build; benchmark study |
| Ubuntu 24.04 (`ubuntu-24.04-arm`) | ARM64 | Native Debug CI, symbolization, Rust integration, Release package build |
| Windows Server 2022 (`windows-2022`) | x64 | Native Debug CI, symbolization, Rust integration, Release package build; benchmark study |
| Windows 11 with Visual Studio 2026 (`windows-11-vs2026-arm`) | ARM64 | Native Debug CI, symbolization, Rust integration, Release package build |

The Linux x64 benchmark runner used glibc 2.39. The package is dynamically linked; the oldest supported glibc version has not been established. CI does not yet test an older Linux userland or older Windows release. Treat compatibility outside the listed runner images as unverified until a dedicated baseline job passes.

The current Windows x64 runner uses the MSVC toolchain on Server 2022. Applications that allocate through memguard must use matching CRT/DLL ownership rules; see [the C ABI contract](../api/c-abi.md). The Windows ARM64 job uses Visual Studio 2026 and is a separate toolchain baseline.

macOS remains deferred. Linux x86 (32-bit) is not a supported target; CLI symbol lookup is explicitly unavailable there.
