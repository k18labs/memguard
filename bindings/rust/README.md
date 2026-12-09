# memguard Rust bindings

This crate provides safe ownership wrappers over Memguard's current C API. The API is pre-stable: binary compatibility is not guaranteed before v1.0. See the [ABI policy](../../docs/api/abi-policy.md).

Build and install the memguard shared library with CMake first, then point Cargo at the directory containing `memguard.dll` and its import library (Windows) or `libmemguard.so` (Linux):

```powershell
$env:RUSTFLAGS = "-L native=C:\path\to\memguard\lib"
$env:Path = "C:\path\to\memguard\bin;$env:Path"
cargo test --manifest-path bindings/rust/Cargo.toml
```

Rust allocations borrow the `Runtime`, so Rust prevents runtime shutdown while an allocation wrapper is still alive. The native library and Rust target must use compatible C ABIs and architectures.

`Status` is a transparent `i32` wrapper matching `mg_status_t`; its known values are associated constants. Use `Status::from_raw` and `as_raw` to preserve and inspect values added by a newer native library. `Profile` uses an explicit `i32` representation matching `mg_profile_t`.

## Optional global allocator

The `global-allocator` feature is opt-in. It exports `MemguardGlobal` but does not install it automatically. In an application, declare it once:

```rust
use memguard::MemguardGlobal;

#[global_allocator]
static GLOBAL_ALLOCATOR: MemguardGlobal = MemguardGlobal;
```

Enable the Cargo feature in the application's dependency declaration. Allocations made before `Runtime::new` (and after a successful `Runtime::close`) use Rust's `System` allocator. Allocations made while memguard is active use memguard. Each block stores its owner in a small inline header, so deallocation and reallocation keep using the allocator that created the block even if runtime state changes.

Hold the `Runtime` open while memguard-backed allocations are live. `Runtime::close` returns `Status::Busy` and remains retryable after those allocations are released. Blocks allocated before startup remain system-owned, and do not keep memguard busy. Zero-sized and over-aligned layouts are supported; a failed realloc leaves the original block intact. The inline header and alignment padding add per-allocation memory use. CI exercises the feature on Windows x64 and Linux x64.

For local feature tests, build the shared library first and run `cargo test --features global-allocator` with the same library search-path settings shown above.
