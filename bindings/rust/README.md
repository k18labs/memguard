# memguard Rust bindings

This crate provides safe ownership wrappers over the stable C ABI. Build and install the memguard shared library with CMake first, then point Cargo at the directory containing `memguard.dll` and its import library (Windows) or `libmemguard.so` (Linux):

```powershell
$env:RUSTFLAGS = "-L native=C:\path\to\memguard\lib"
$env:Path = "C:\path\to\memguard\bin;$env:Path"
cargo test --manifest-path bindings/rust/Cargo.toml
```

Rust allocations borrow the `Runtime`, so Rust prevents runtime shutdown while an allocation wrapper is still alive. The native library and Rust target must use compatible C ABIs and architectures.
