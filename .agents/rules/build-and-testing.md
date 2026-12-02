# Build (`Makefile`) and Testing Rules

## Makefile Conventions
- Keep the root `Makefile` self-contained and readable, using standard variables (`CC`, `CFLAGS`, `LDFLAGS`, `LDLIBS`).
- Provide standard phony targets: `all`, `lib`, `test`, `clean`.
- Place all build outputs (`.o`, `.d`, `.a`, test binaries) under `build/` and create required subdirectories automatically (`mkdir -p $(@D)`).
- Generate header dependency files (`-MMD -MP`) so header edits trigger accurate rebuilds.
- Support an optional sanitizer mode (e.g., `make ASAN=1 test`) that enables `-fsanitize=address,undefined -fno-omit-frame-pointer -g`.
- Do not include or compile anything inside `backup/`.

## Testing Standards
- Every new module, query builder feature, or bug fix must include unit tests in `tests/`.
- Use SQLite in-memory databases (`":memory:"`) for unit tests so tests are fast, deterministic, and leave no files on disk.
- Test both happy paths and failure paths: `NULL` arguments, empty results, invalid SQL/identifiers, constraint violations, and rollback behavior.
- Verify that tests pass cleanly under AddressSanitizer and UndefinedBehaviorSanitizer with zero leaks and zero warnings.
