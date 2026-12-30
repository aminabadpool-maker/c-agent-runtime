# c-agent-runtime

Deterministic C11 runtime for agent execution, arena-backed binary IPC, and sandboxed tool runners.

## Validation

Run the release tests and the sanitizer suites with:

```sh
make release
make asan
make ubsan
```

GitHub Actions runs these checks with both GCC and Clang using strict C11 warnings.
