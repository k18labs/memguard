# memguard

Cross-platform heap hardening, allocation management, and runtime diagnostics for native applications.

> **Status:** early development. The design is a specification, not a claim that the listed protections or platforms are already implemented. The current code contains checked arithmetic, Windows/Linux virtual-memory primitives, a bounded ownership metadata index, a bounded diagnostic event queue, and a strict schema-v1 configuration parser; the production allocator and runtime policy are still under development.

## Design

See [DESIGN.md](DESIGN.md) for the architecture, API goals, protection model, supported-platform plan, and release gates.

## Build

Requirements: CMake 3.25 or newer, Ninja, and a C++20 compiler.

```sh
cmake --preset debug
cmake --build --preset debug
ctest --preset debug
```

The static library target is `memguard::core`; the shared library is also built by default. CMake presets are provided for debug, release, sanitizer, and benchmark builds. Install the package with `cmake --install out/build/debug --prefix out/install`. Then configure a consumer with `-DCMAKE_PREFIX_PATH=out/install`; `find_package(memguard CONFIG REQUIRED)` provides `memguard::core` and `memguard::shared`.

## Current CLI

The early CLI supports `memguard version`, `memguard capabilities`, `memguard doctor`, and `memguard config validate FILE`. `doctor` checks the current Windows/Linux virtual-memory adapter; it does not claim to validate allocator protections.

## Platform scope

Initial native implementation work targets Windows and Linux x86-64. macOS development is deferred. Other architecture support will be stated only after native validation.

## Security scope

memguard is planned as an in-process heap hardening aid. It is not a process sandbox and does not provide universal memory safety. No implementation, security audit, or benchmark results are claimed at this stage.

## License

The design proposes Apache-2.0. A license will be included before distribution of a release build.
