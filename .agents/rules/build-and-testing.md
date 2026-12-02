# Build (`Makefile`) and Testing Rules

## Makefile Conventions
- Keep the root `Makefile` self-contained and readable, using standard variables (`CC`, `CFLAGS`, `LDFLAGS`, `LDLIBS`).
- Provide standard phony targets: `all`, `lib`, `test`, `clean`.
- Place all build outputs (`.o`, `.d`, `.a`, test binaries) under `build/` and create required subdirectories automatically (`mkdir -p $(@D)`).
- Generate header dependency files (`-MMD -MP`) so header edits trigger accurate rebuilds.
- Support an optional sanitizer mode (e.g., `make ASAN=1 test`) that enables `-fsanitize=address,undefined -fno-omit-frame-pointer -g`.
- Do not include or compile anything inside `backup/`.

## Automated Regression Testing
- All tests in `tests/` form the project's **automated regression test suite**, executed via `make test` and `make ASAN=1 test`.
- **Every new feature** must be backed by a spec (`specs/TEMPLATE.md`) and automated regression tests covering its acceptance criteria before being considered complete.
- **Every bug fix** must add a regression test that reproduces the bug so it can never silently return.
- A change may **only** be finalized if **100% of the automated regression suite passes** (both newly added tests and all existing tests across the repository).
- Use SQLite in-memory databases (`":memory:"`) for unit and regression tests so tests are fast, deterministic, isolated, and leave no files on disk.
- Test both happy paths and failure paths: `NULL` arguments, empty results, invalid SQL/identifiers, constraint violations, and rollback behavior.
- Verify that the full regression suite passes cleanly under AddressSanitizer and UndefinedBehaviorSanitizer with zero leaks and zero warnings.
