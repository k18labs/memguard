# Security policy

## Scope

memguard is an in-process heap hardening aid for accidental memory errors and supported heap-corruption cases. It is not a process sandbox, a complete memory-safety system, or a boundary against code already executing inside the process.

The native implementation currently targets Windows x86-64 and Linux x86-64. macOS development and CI are deferred. The allocator currently uses one virtual-memory mapping per allocation; size-class slabs, medium spans, access-fault handlers, and full profile coverage are not implemented. Stack traces are unavailable and are reported as degraded coverage when requested.

## Reporting a security issue

Please use GitHub's private vulnerability reporting for `k18labs/memguard`. Include the affected commit, operating system/compiler, configuration profile, a minimal reproduction, and any relevant crash or diagnostic output. Do not include application memory contents, credentials, or private paths unless required to reproduce the issue.

Security reports are reviewed as time permits. Do not treat this early-development repository as a production security control.

## Security behavior

- Configuration is validated before allocator initialization; unknown schema fields are rejected.
- Allocation metadata and diagnostic event storage have fixed capacities.
- JSON and SARIF reports are byte bounded and omit memory contents, environment variables, and absolute paths.
- Invalid frees and tracked redzone corruption are reported; the C API terminates on invalid free, double free, redzone corruption, and metadata corruption.
- Optional protection degradation is reported. Requested stack traces are not collected by this implementation.
- A process with arbitrary code execution can interfere with an in-process allocator.
