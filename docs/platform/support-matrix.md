# Validated platform matrix

These are the minimum operating-system baselines claimed for the 0.1 release line. Each listed platform has a native build and test job; compatibility with older operating-system or C runtime versions is not claimed.

| Operating system and runner | Architecture | Validation |
|---|---|---|
| Ubuntu 22.04 (`ubuntu-22.04`) | x86-64 | Native Debug compatibility CI and Release package build; glibc 2.35 |
| Ubuntu 24.04 (`ubuntu-24.04`) | x86-64 | Native Debug CI, sanitizer CI, symbolization, Rust integration; benchmark study |
| Ubuntu 24.04 (`ubuntu-24.04-arm`) | ARM64 | Native Debug CI, symbolization, Rust integration, Release package build |
| Windows Server 2022 (`windows-2022`) | x64 | Native Debug CI, symbolization, Rust integration, Release package build; benchmark study |
| Windows 11 with Visual Studio 2026 (`windows-11-vs2026-arm`) | ARM64 | Native Debug CI, symbolization, Rust integration, Release package build |

The support floors for this release line are Ubuntu 22.04/glibc 2.35 for Linux x86-64, Ubuntu 24.04 for Linux ARM64, Windows Server 2022 for Windows x64, and Windows 11 for Windows ARM64. These floors match the native release build/test runners. Older Linux/glibc and Windows versions are unsupported until separately validated. The x86-64 benchmark runner uses Ubuntu 24.04 with glibc 2.39; that is a benchmark environment, not the x86-64 support floor.

The current Windows x64 runner uses the MSVC toolchain on Server 2022. Applications that allocate through memguard must use matching CRT/DLL ownership rules; see [the C ABI contract](../api/c-abi.md). The Windows ARM64 job uses Visual Studio 2026 and is a separate toolchain baseline.

macOS remains deferred. Linux x86 (32-bit) is not a supported target; CLI symbol lookup is explicitly unavailable there.
