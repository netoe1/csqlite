# C Style, Naming, and Memory Safety Rules

## Simplicity, Readability, and Efficiency
- Prioritize **clean, simple, safe, and efficient** code that any developer can read, understand, and maintain.
- Prefer straightforward, predictable solutions that work reliably over clever or complex abstractions that are fragile or hard to follow.
- Keep functions small, focused on a single responsibility, with clear control flow and descriptive names.
- Avoid premature optimization, macro magic, and unnecessary indirection.

## Code Documentation & Comments
- Write all comments in **English** to make the codebase easy to read and navigate for every developer.
- Document every public header symbol (structs, enums, and functions) with concise comments explaining its purpose, parameter expectations, memory/resource ownership, and return values.
- Add brief, pertinent comments in implementation files whenever a non-obvious invariant, SQLite quirk, error-mapping choice, or cleanup path would help a future reader.
- Keep comments meaningful: explain intent, contracts, and edge cases rather than restating trivial C syntax.

## Language Standard & Warnings
- Target **C11** (`-std=c11`). Avoid compiler-specific extensions unless guarded and strictly necessary.
- Code must compile cleanly under `-Wall -Wextra -Werror -Wpedantic`.

## Naming & API Conventions
- Prefix all public functions, structs, enums, and typedefs with `csqlite_` (e.g., `csqlite_conn`, `csqlite_query_select`).
- Prefix all public macros and enum constants with `CSQLITE_` (e.g., `CSQLITE_OK`, `CSQLITE_ERR_NOMEM`).
- Mark all file-private helper functions and variables as `static`.
- Use include guards in every header following the pattern `CSQLITE_<PATH_OR_NAME>_H`.
- Use `const` wherever data is not mutated.

## Memory Management
- Every heap allocation must have a clear single owner and a documented cleanup function (e.g., `csqlite_query_destroy`).
- Always check the return value of `malloc`, `calloc`, and `realloc` and handle allocation failure gracefully.
- Zero-initialize structs before use (`= {0}` or `memset`).
- Set freed pointers to `NULL` inside destroy/close functions to prevent use-after-free and double-free bugs.
- Never use unsafe string functions (`sprintf`, `strcpy`, `strcat`, `gets`). Use bounded alternatives (`snprintf`, explicit length tracking, or a dynamic string buffer).

## Error Handling
- **Never** call `exit()`, `abort()`, or `_Exit()` inside library code.
- **Never** write directly to `stdout` or `stderr` from library functions (no stray `printf`/`fprintf` calls).
- Validate all pointer arguments at public API boundaries and return an explicit `csqlite_status` error code on invalid input.
- Prefer a single cleanup path (`goto cleanup;`) inside complex functions to guarantee resources are released on every error path.
