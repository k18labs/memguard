# Contributing

## Build and verify

Requirements: CMake 3.25+, Ninja for the provided presets, and a C++20 compiler. Rust examples and bindings also require a Rust stable toolchain and a compatible built shared library.

```sh
cmake --preset debug
cmake --build --preset debug
ctest --preset debug
cmake --preset release
cmake --build --preset release
ctest --preset release
```

The sanitizer preset is available on compatible toolchains. The benchmark preset builds `memguard benchmark`; its results are measurements, not release thresholds.

## Scope and support

Follow [DESIGN.md](DESIGN.md) and update the implementation plan when requirements change. Native development and CI currently cover Windows x86-64 and Linux x86-64. macOS work is explicitly deferred. Do not claim feature or platform support from a cross-build alone.

Keep allocator limits explicit, use checked arithmetic for sizes and offsets, and preserve the original allocation when resize fails. New diagnostics must remain bounded and privacy safe. C ABI functions must contain exceptions. Do not add telemetry or network services.

## Changes

Add focused tests for behavior changes and run the relevant presets. Keep C, C++, and Rust ownership domains matched. Report unsupported behavior and protection degradation in the docs and capability output. Avoid publishing release or security claims without the documented release gates.
