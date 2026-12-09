# vNET config validation allocator comparison

This is a same-host comparison of the vNET CLI's production configuration validation command, using the system allocator and Memguard's balanced global allocator. It is a real CLI process path, but it parses and validates one configuration file; it does not exercise vNET network traffic or the dataplane.

## Result

| Backend | Median process time | P95 process time | Median peak working set | P95 peak working set |
|---|---:|---:|---:|---:|
| System allocator | 22.21 ms | 23.63 ms | 5.44 MiB | 5.55 MiB |
| Memguard balanced | 26.35 ms | 28.07 ms | 5.20 MiB | 6.30 MiB |

For this command, Memguard had 18.7% higher median process time and 18.8% higher P95 process time. The sampled median peak working set was 4.3% lower and P95 was 13.4% higher; the short run and sampling variability make these memory figures inconclusive. The latency result is below the provisional balanced-profile limit for this one command, but it does not show that the project-wide application-overhead or initial-RSS goals are met.

## Method

- 100 paired runs per backend, with one warm-up per backend.
- Each run starts a fresh Release `vnet.exe` process and validates `examples/production.toml`.
- Backend order alternates between pairs. Both binaries use the same vNET source commit, Rust toolchain, configuration, and host.
- Elapsed time covers process startup through exit and draining its small stdout/stderr output. Peak working set is sampled while each process runs at approximately 1 ms intervals; short-lived peaks may be missed. This run obtained samples for all 100 launches per backend, but those samples do not guarantee capture of every transient peak.
- P95 uses nearest-rank selection. The raw samples, exit status, outputs, host metadata, compiler version, source revisions, and binary hashes are in [`results.json`](results.json).
- Memguard's native library is identified by SHA-256 in the raw results. Allocator-internal statistics are not available from this application process.

Host: Windows 11 Pro build 26200, AMD Ryzen 7 7800X3D. vNET commit: `200caf16b2a347992933782493a7bd72775bf198`. Memguard Rust binding commit: `15421d6a9edd9cb52c60d948d467caabf0524c89`. Both executables were built with the MSVC Rust toolchain in Release mode; the Memguard build used the balanced profile.

## Reproduction

From the vNET repository, build and save both binaries:

```powershell
cargo +stable-x86_64-pc-windows-msvc build --release -p vnet-cli --bin vnet
New-Item -ItemType Directory -Force target\allocator-comparison | Out-Null
Copy-Item target\release\vnet.exe target\allocator-comparison\vnet-system.exe -Force

$env:RUSTFLAGS = '-L native=C:\path\to\memguard\lib'
cargo +stable-x86_64-pc-windows-msvc build --release -p vnet-cli --features vnet-cli/memguard --bin vnet
Copy-Item target\release\vnet.exe target\allocator-comparison\vnet-memguard.exe -Force
```

Then run the script from the Memguard repository, replacing the two paths with the local checkout and native DLL directory:

```powershell
& .\docs\benchmark-results\2026-12-09-vnet-validation-win-x64\run.ps1 `
  -VnetRoot C:\path\to\vNET `
  -MemguardDllDirectory C:\path\to\memguard\bin
```
