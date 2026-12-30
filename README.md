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

## Plugin registry

The static plugin registry copies bounded plugin names into caller-owned storage
and does not allocate memory. Negotiation selects the highest ABI version
supported by both host and plugin, then returns the intersection of their
capability bitsets after checking required capabilities. Match pointers refer to
registry storage and remain valid until that storage is changed. The registry
does not load shared libraries.
