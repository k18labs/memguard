# Offline Stack Symbolization Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. All implementation checklist items are complete.

**Goal:** Add bounded offline function and source-line symbolization for memguard JSON and SARIF reports on Linux x86-64/AArch64 and Windows x86-64/ARM64.

**Status:** Implementation checklist complete on `main` at `c5a722d`. Hosted native CI validates Linux and Windows x86-64 and ARM64; remaining release-level gaps are recorded in [design coverage](../../design-coverage.md).

**Architecture:** Keep capture fixed-size and allocation-free by recording each raw address and its containing module base. Add optional module-base arrays to reports without removing `stack_trace`. A CLI-only symbolization layer parses reports, accepts explicit base-to-image mappings, and calls libdwfl for ELF/DWARF or DbgHelp for PE/PDB; the allocator core does not depend on either symbol library.

**Tech Stack:** C++20, CMake/CTest, libdwfl/libdw on Linux when available, Windows DbgHelp, existing bounded JSON/SARIF report code.

**Spec:** [2026-12-09-memguard-symbolization-design.md](../specs/2026-12-09-memguard-symbolization-design.md)

## Global Constraints

- Support claims remain limited to native Linux x86-64/AArch64 and Windows x86-64/ARM64; macOS is out of scope.
- Preserve `stack_trace` and schema version 1; new `stack_module_bases` data is optional and additive.
- Capture no more than eight frames and perform no module or symbol lookup in allocator enforcement or fault-sensitive callbacks.
- Keep symbol libraries out of `memguard_core`; Linux symbolization must be optional if libdwfl is unavailable.
- Read and write no more than 1 MiB per source report or symbolization result.
- Accept symbol images only through explicit repeated `--module-base 0xBASE=IMAGE` arguments; do not search paths or contact services.
- Do not write module paths or absolute source paths to reports or symbolization output; use source basenames.
- Keep the source report unchanged and preserve unresolved frames in the output.

## Review Focus

- A module-base array with a different length from `stack_trace` must be rejected as malformed, not silently paired.
- Subtraction/addition for module-relative addresses must use checked arithmetic; underflow and overflow must fail cleanly.
- Duplicate, zero, malformed, or unmatched module-base mappings must not select an arbitrary image.
- Missing or stripped symbols must retain the frame as unresolved and must not fail or corrupt the source report.
- Debug paths embedded in DWARF/PDB must not appear as absolute paths in the generated result.

---

## File Structure

- `include/memguard/trace/event_buffer.hpp`: fixed-size event metadata for module bases.
- `include/memguard/platform/stack_trace.hpp`, `src/platform/stack_trace.cpp`: capture raw frames and module bases on supported systems.
- `src/report/json_report.cpp`: additive module-base serialization in JSON and SARIF.
- `src/cli/main.cpp`: command routing, bounded input/output, and user-facing errors.
- `src/cli/symbolization_report.hpp/.cpp`: bounded extraction of stack frames and module bases from JSON/SARIF.
- `src/symbol/symbolizer.hpp`: internal request/result interface shared by platform backends.
- `src/symbol/linux_symbolizer.cpp`, `src/symbol/windows_symbolizer.cpp`: native symbol backends.
- `CMakeLists.txt`, `.github/workflows/ci.yml`: optional Linux libdwfl detection, Windows DbgHelp link, and required CI dependency setup.
- `tests/unit/platform/`, `tests/diagnostics/`, `tests/cli/`, `tests/symbol/`: capture, report, parser, and native symbol fixtures.
- `README.md`, `docs/api/c-abi.md`, `docs/design-coverage.md`: CLI usage, data/privacy behavior, and current support limits.

## Tasks

### Task 1: Capture module bases beside raw frames

**Files:**
- Modify: `include/memguard/trace/event_buffer.hpp`
- Modify: `include/memguard/platform/stack_trace.hpp`
- Modify: `src/platform/stack_trace.cpp`
- Modify: `src/alloc/allocator.cpp`
- Modify: `CMakeLists.txt`
- Test: `tests/unit/platform/stack_trace_test.cpp`
- Test: `tests/diagnostics/stack_trace_event_test.cpp`

**Interfaces:**
- Add `std::array<std::uint64_t, 8> stack_module_bases` to `trace::Event`.
- Keep `capture_stack_trace(std::uint64_t* frames, std::size_t capacity) noexcept` as raw-address capture; do not query module state in event producers.
- Add `std::uint64_t module_base_for_address(std::uint64_t address) noexcept` for bounded platform lookup and direct unknown-address tests.
- A zero module base represents an address that could not be associated with a loaded image.
- In `alloc::try_read_event`, resolve module bases only after removing an event from the bounded ring; this operates on the consumer's copy and outside the allocator mutex. Lookup reflects the mappings at report consumption. An unmapped address yields zero. A replacement image that reuses the address may be associated with the frame.

- [x] Add platform tests asserting raw frames are bounded, each nonzero module base is no greater than its address, and unknown addresses remain unresolved; add an event-consumer test verifying module bases are filled after dequeue.
- [x] Run `cmake --build --preset debug --parallel` and focused `ctest --test-dir out/build/debug -R "stack_trace" --output-on-failure`; confirm the new assertions fail before implementation.
- [x] Implement post-dequeue lookup: Linux uses `dladdr` for `dli_fbase`; Windows uses `VirtualQuery` and `AllocationBase`; leave base zero on lookup failure. Event producers enqueue raw addresses without module lookup while holding the allocator mutex.
- [x] Run the focused tests on Windows and Linux CI, then run the full Debug suite.
- [x] Commit the capture slice.

### Task 2: Serialize optional module bases in reports

**Files:**
- Modify: `src/report/json_report.cpp`
- Modify: `tests/diagnostics/json_report_test.cpp`
- Modify: `tests/diagnostics/sarif_report_test.cpp`
- Modify: `src/cli/main.cpp`
- Modify: `tests/cli/inspect_report.cmake` and report fixtures

**Interfaces:**
- JSON event field: `stack_module_bases`, a string-encoded hexadecimal array parallel to `stack_trace`.
- SARIF result property: same field and encoding.
- Existing reports without the new field remain valid.

- [x] Add JSON and SARIF tests for populated bases, all-zero/unavailable bases, no-stack events, and unchanged legacy raw-address data.
- [x] Add CLI inspect cases rejecting non-arrays, malformed hex values, and unequal parallel array lengths while continuing to accept old fixtures.
- [x] Run the focused report/inspect tests and confirm new-field tests fail first.
- [x] Serialize bounded base arrays; extend validation to require equal lengths and a maximum of eight.
- [x] Run report and inspect suites plus full Debug CTest.
- [x] Commit the report format slice.

### Task 3: Define bounded symbolization input and output

**Files:**
- Create: `src/cli/symbolization_report.hpp`
- Create: `src/cli/symbolization_report.cpp`
- Create: `tests/cli/symbolization_report_test.cpp`
- Modify: `CMakeLists.txt`

**Interfaces:**
- `bool parse_symbolization_report(std::string_view input, std::vector<ReportedFrame>* frames, std::string* format) noexcept`.
- `ReportedFrame` contains `event_index`, `frame_index`, `address`, and `module_base` as `std::uint64_t`.
- JSON reads `events[].stack_trace` and optional `events[].stack_module_bases`; SARIF reads the same properties under `runs[].results[].properties`.
- Result records contain `event_index`, `frame_index`, raw `address`, `module_base`, checked `module_offset`, `status`, and optional `function`, source basename, and line.

- [x] Add parser tests for JSON and SARIF, legacy reports with no module bases, invalid frame arrays, unequal arrays, duplicate keys, depth limit, and 1 MiB input limit.
- [x] Add output tests verifying unresolved frames are preserved and absolute source paths are reduced to basenames.
- [x] Run focused parser tests and confirm new cases fail first.
- [x] Implement a fixed result schema and bounded JSON writer; avoid preserving any path from the input report.
- [x] Run parser/output tests plus existing inspect tests.
- [x] Commit the bounded report parsing slice.

### Task 4: Implement native Linux ELF/DWARF symbolization

**Files:**
- Create: `src/symbol/symbolizer.hpp`
- Create: `src/symbol/linux_symbolizer.cpp`
- Create: `tests/symbol/linux_symbolizer_test.cpp`
- Modify: `CMakeLists.txt`
- Modify: `.github/workflows/ci.yml`

**Interfaces:**
- Internal `SymbolizationResult symbolize_image(const std::filesystem::path& image, std::uint64_t module_base, std::uint64_t address) noexcept`.
- Result states are `resolved`, `unresolved`, and `invalid`; resolved results may include a function, source basename, and line number.
- Detect `libdwfl` through pkg-config for the CLI only. When unavailable, build the allocator and CLI without Linux symbolization and report the capability as unavailable.

- [x] Add a Linux native fixture compiled with DWARF and one known function/line; assert resolution by module-relative address.
- [x] Add tests for missing debug data, invalid module-relative addresses, and absolute DWARF source paths being reduced to basenames.
- [x] Add `libdw-dev` to the Linux CI setup and verify the fixture fails before backend implementation.
- [x] Implement local ELF/DWARF resolution through libdwfl with no subprocess or network access.
- [x] Run the Linux symbol test and full Linux Debug CTest; verify a no-libdwfl configure still builds and clearly reports the unavailable capability.
- [x] Commit the Linux backend slice.

### Task 5: Implement native Windows PE/PDB symbolization

**Files:**
- Create: `src/symbol/windows_symbolizer.cpp`
- Create: `tests/symbol/windows_symbolizer_test.cpp`
- Modify: `CMakeLists.txt`

**Interfaces:**
- Implement the same `SymbolizationResult symbolize_image(...)` contract as Task 4.
- Serialize DbgHelp operations with an internal mutex; initialize and clean up symbol state within the symbolization operation.

- [x] Add a Windows fixture with a known non-inlined function and PDB line data; assert resolution by captured module-relative address.
- [x] Add tests for missing PDB, unresolved addresses, and source path basename behavior.
- [x] Link `Dbghelp` only into the CLI/test targets and verify the Windows fixture fails before backend implementation.
- [x] Implement local PE/PDB symbol lookup with DbgHelp; do not invoke it from event capture or allocator paths.
- [x] Run the Windows symbol test and full Windows Debug CTest.
- [x] Commit the Windows backend slice.

### Task 6: Add `memguard symbolize` and end-to-end validation

**Files:**
- Modify: `src/cli/main.cpp`
- Modify: `src/cli/symbolization_report.hpp/.cpp`
- Modify: `tests/cli/`
- Modify: `README.md`
- Modify: `docs/api/c-abi.md`
- Modify: `docs/design-coverage.md`

**Interfaces:**
- CLI: `memguard symbolize REPORT --module-base 0xBASE=IMAGE [--module-base 0xBASE=IMAGE ...] [--output FILE]`.
- Duplicate or malformed mappings return usage errors; absent mapping for a frame yields unresolved output.
- Without `--output`, write the bounded JSON result to stdout; with it, atomically write a separate file and never modify the source report.
- Add a capability line for native symbolization availability on the current platform.

- [x] Add CLI tests for JSON and SARIF inputs, multiple module maps, malformed/duplicate/zero bases, missing symbols, unresolved frames, output limits, stdout output, atomic file output, and source-report preservation.
- [x] Add an end-to-end test on Linux and Windows where at least one captured frame resolves against a local symbol image.
- [x] Add CTest cases for usage errors and a build where Linux symbolization is unavailable.
- [x] Implement argument parsing, checked address subtraction, native backend dispatch, and a separate result write path using the existing atomic file helper.
- [x] Update CLI help, capabilities, README, C ABI diagnostics docs, and the coverage checklist with the exact platform/dependency behavior.
- [x] Run local Debug, Release, and Sanitizer CTest suites; run full Linux/Windows CI and CodeQL.
- [x] Commit the CLI integration slice and push all verified commits.

## Verification

- Unit and integration tests must prove one known function/line resolves on each native target.
- Old schema-v1 JSON/SARIF without module bases must still inspect and symbolize to an explicit unresolved result.
- Run Debug, Release, and Sanitizer suites on Windows; run Debug and Sanitizer-compatible suites in Linux CI.
- Confirm the allocator core has no link dependency on libdwfl or DbgHelp.
- Confirm CI CodeQL passes and `git diff --check` is clean before each push.

## Decisions

- The user approved native DWARF/PDB support; external symbolizer processes are not used.
- Symbol images are selected explicitly by module base. No report path guessing or network symbol server is allowed.
- Linux symbolization is optional when libdwfl is missing; this does not disable stack capture or the allocator.
- Function names and source basenames may be emitted; absolute paths are omitted.
- macOS implementation and validation remain deferred by the user.
