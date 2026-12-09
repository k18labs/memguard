# Coverage-guided fuzzing

The deterministic CTest fuzz smoke checks run on every supported CI platform. Coverage-guided targets use Clang libFuzzer and are currently supported on Linux only.

Configure and build the targets:

```sh
cmake --preset fuzz
cmake --build --preset fuzz --target memguard_config_parser_fuzzer memguard_allocation_request_fuzzer
```

Run a bounded local session:

```sh
out/build/fuzz/memguard_config_parser_fuzzer -max_len=4096 -max_total_time=60
out/build/fuzz/memguard_allocation_request_fuzzer -max_len=16 -max_total_time=60
```

The config target exercises the TOML parser and validator with arbitrary byte strings. The allocation target initializes the allocator once per process, limits each request to 64 KiB and alignment to 4 KiB, checks successful allocation alignment and zeroing, releases the allocation, and validates the heap after every input. AddressSanitizer, UndefinedBehaviorSanitizer, and libFuzzer coverage instrumentation are enabled for the core library and harnesses. These bounded jobs find crashes and invariant violations; they do not prove the absence of defects. The CI run uses short time limits and does not commit generated corpus artifacts.
