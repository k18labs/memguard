# Offline stack symbolization design

## Intent

Implement the offline symbolization requirement in `DESIGN.md` sections 4, 13, and 18 for native Linux and Windows x86-64 and ARM64 targets. A user should be able to take a JSON or SARIF report produced by memguard and resolve captured stack frames against local debug information, without contacting a service or changing the report's privacy defaults. Linux symbolization remains optional when libdw/libelf are missing; Windows uses the native SDK's DbgHelp.

## Pre-implementation behavior

Before this work, memguard captured up to eight raw process addresses in `trace::Event` when configured. JSON and SARIF serialized these as `stack_trace` values. Reports lacked module identity and relative offsets, and the CLI had no symbol lookup. Fault notification itself uses the emergency path; symbolization must remain outside that path.

## Goals

- Preserve the existing raw `stack_trace` field and old report-reader behavior.
- Record enough bounded per-frame module data to relocate an address within the same image after the process exits.
- Add `memguard symbolize` for JSON and SARIF reports. It reads a bounded report, accepts explicit local symbol-file mappings, and emits a separate bounded result containing resolved function and source-line information when available.
- Support ELF/DWARF on Linux and PE/PDB on Windows using local files only.
- Keep absolute paths and memory contents out of the source report. File paths supplied on the CLI may appear in the symbolization result only when the user explicitly asks for them.
- Preserve unresolved frames and report missing or mismatched symbol files without treating them as confirmed memory errors.
- Keep module lookup and symbol processing out of allocation enforcement and fault-sensitive callbacks. Keep event collection fixed-size and allocation-free.

## Non-goals

- macOS support or validation, per the user's platform constraint.
- Symbolization of stripped binaries without matching debug files.
- Network symbol servers, automatic package downloads, or implicit filesystem-wide searches.
- Changing stack-capture sampling, fault classification, or allocator enforcement.
- Making schema-v1 reports without module metadata symbolizable retroactively; old reports remain readable and yield an explicit unresolved result.

## Approaches considered

1. **Native platform symbol APIs (selected):** use local ELF/DWARF facilities on Linux and Windows DbgHelp/PDB APIs on Windows. This supports the design's target symbol formats and avoids shelling out, at the cost of platform-specific CLI code and a Linux symbolization dependency.
2. **External symbolizer process:** invoke `addr2line` or `llvm-symbolizer`. This reduces library code but depends on user-installed tools, introduces subprocess quoting and error handling, and provides less consistent PDB behavior.

## Design

### Capture metadata

Extend the fixed-size event with a module base for each captured address. Event producers preserve raw addresses and queue the event while holding the allocator lock; they do not query loaded modules. When a report consumer removes an event from the bounded event buffer, it resolves each frame's module base outside the allocator lock (`dladdr`/ELF loader information on Linux; `VirtualQuery` allocation base on Windows) and fills its local event copy. A zero base means the frame could not be associated with a currently loaded module and remains unresolved. Module lookup uses the mappings present at dequeue. If no image covers a captured address at that point, the base is zero. If another image has reused the address range, the frame can be associated with the replacement image because capture-time image identity is unavailable.

Serialize module bases in an optional `stack_module_bases` array parallel to `stack_trace`. This is additive to the current schema-v1 report fields. Arrays must have the same length, remain capped at eight values, and be rejected by `inspect` when malformed. Reports continue to omit module paths. Absolute addresses are already part of configured stack traces; the new base field is emitted only when stack capture is enabled.

### Symbolization command

Add a command of the form:

```text
memguard symbolize REPORT.json --module-base 0xBASE=IMAGE [--module-base 0xBASE=IMAGE ...] [--output FILE]
memguard symbolize REPORT.sarif --module-base 0xBASE=IMAGE [--module-base 0xBASE=IMAGE ...] [--output FILE]
```

Each mapping names a module base found in the report and the local executable or debug-symbol image to use for that module. The user can provide multiple mappings for applications that use shared libraries. The command does not guess module files or resolve paths from report contents. It computes each raw module-relative offset with checked arithmetic and uses the byte preceding the saved return address to look up the call site when that byte is in the same module. It resolves functions and source lines when the corresponding local debug data exists, and retains an unresolved entry otherwise. Without `--output`, it writes the symbolization result to standard output; with it, it atomically writes a separate JSON result and leaves the source report untouched.

The result includes a schema version, source report format, module base, relative offset, raw address, resolution status, and any available function/file/line fields. Local paths are omitted unless a future explicit output option is designed. Source reports and generated results are each capped at 1 MiB.

### Platform implementation

- Linux: use ELF module-relative addresses and local DWARF data through a maintained native symbol library available in the target build environment. CMake must detect the dependency for the CLI, report a clear capability when it is absent, and avoid making the allocator core depend on it.
- Windows: use DbgHelp with the supplied image/PDB mapping; serialize DbgHelp access because its symbol APIs have process-global state and are not thread-safe. Link the Windows SDK library, which is already part of the supported toolchain.
- No symbol-file lookup occurs in the allocator, event producer, signal handler, or emergency report path.

## Failure behavior

Invalid reports, malformed base/address arrays, duplicate mappings, invalid numeric bases, files over the bound, and arithmetic overflow produce clear CLI errors. Missing symbol files, absent symbols, or unresolved addresses produce per-frame unresolved statuses and do not discard the raw frame. The original report is never modified. Symbolization errors do not alter runtime protection decisions.

## Validation

- Unit tests for module-base capture on both supported OSes, including an unassociated address and bounded frame counts.
- JSON and SARIF tests for additive module-base output, old-report compatibility, malformed parallel arrays, and byte limits.
- CLI fixtures for valid and invalid mappings, unresolved frames, missing symbols, bounded output, and source-report preservation.
- Native symbol fixtures: a Linux executable with DWARF function/line data and a Windows executable/PDB with function/line data. Verify at least one known frame resolves on each platform.
- Full Debug, Release, Sanitizer-compatible, Linux x86-64 CI, and Windows x86-64 CI runs. No macOS work.

## Remaining implementation choices

The implementer may choose the exact maintained Linux native symbol library and the detailed output schema, provided the CLI is optional when the dependency is absent, the allocator core remains dependency-free, all report processing stays bounded, and the privacy and compatibility requirements above hold.
