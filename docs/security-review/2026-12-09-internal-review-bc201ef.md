# Internal security review follow-up

## Scope

A focused Codex Security Standard review examined the Linux and Windows source snapshot at `b830aa7`. It covered the C ABI and configuration parser, allocator and fault-notification synchronization, Rust ownership adapter, CLI report parsing and offline symbolization, and release workflow policy. macOS was excluded at the user's direction. This was an internal, partial review; it did not inspect every file in the 4,806-file snapshot and does not satisfy the required independent external security review.

## Finding and remediation

The review found one low-severity resource-exhaustion issue (CWE-400): `mg_config_load_toml` converted an unbounded NUL-terminated `const char*` to `std::string_view` before the parser enforced its 64 KiB limit. A caller forwarding attacker-controlled TOML could therefore incur a full-length scan before rejection.

Commit [`bc201ef`](https://github.com/k18labs/memguard/commit/bc201ef) now bounds the terminator scan at 64 KiB before constructing the view and returns `MG_STATUS_LIMIT_EXCEEDED` for oversized input. The regression test failed before the fix and passes afterward.

That commit also serializes fault-region registry writers across allocator shards. The handler remains lock-free; a concurrent-writer regression verifies readers cannot observe a falsely stable sequence-counter snapshot.

## Validation

- Windows Debug build and full CTest suite: 63/63 passed.
- [Four-platform CI](https://github.com/k18labs/memguard/actions/runs/48387449379): Linux and Windows x64/ARM64, Ubuntu 22.04 compatibility, sanitizer and fuzz smoke, Rust integration all passed.
- [CodeQL](https://github.com/k18labs/memguard/actions/runs/48387448720): all configured language analyses passed.

These checks validate the remediation and repository build state. They do not replace a complete independent security review.

## Remaining release gate

An independent external security review remains required before production security claims. Representative end-to-end performance and memory evidence, legal name clearance, and the stable ABI baseline also remain open in `DESIGN.md`. The user has deferred macOS work.
