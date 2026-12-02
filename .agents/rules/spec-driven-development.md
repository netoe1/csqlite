# Spec-Driven Development Rules

This repository follows **Spec-Driven Development (SDD)** combined with **Automated Regression Testing**. No new feature, module, or public API change may be implemented without a specific specification based on `specs/TEMPLATE.md` and corresponding automated regression tests.

## Spec Location, Naming & Template
- Store all specifications under `specs/` at the repository root.
- Every spec **must** follow the structure defined in `specs/TEMPLATE.md`.
- Name spec files sequentially by topic: `specs/NNN-<feature-name>.md` (e.g., `specs/001-error-handling.md`, `specs/002-connection.md`, `specs/003-query-builder.md`).

## Specificity Requirements
Every spec **must** be concrete and unambiguous. Avoid vague descriptions; explicitly specify:
1. **Scope & Non-Goals**: What is included and what is explicitly out of scope.
2. **Exact Public API**: Concrete C11 types, structs, enums, macros, and function signatures (including `const` qualifiers, pointer nullability, and return types).
3. **Behavior & Invariants**: Step-by-step expected behavior, generated SQL format (when applicable), parameter binding rules, and state transitions.
4. **Memory & Resource Ownership**: Who allocates and who frees every resource, plus behavior on `NULL`, empty inputs, and repeated destroy/close calls.
5. **Error Handling**: Every failure condition mapped to its exact `csqlite_status` error code.
6. **Automated Regression Test Cases & Acceptance Criteria**: Specific, verifiable test scenarios covering happy paths, boundary conditions, and error paths.

## Mandatory Workflow
1. **Inspect repository context first**: Read existing specs, headers, implementation, and tests so new designs stay consistent with the codebase.
2. **Stop if anything is unclear**: If requirements, edge cases, or design decisions are ambiguous, ask the user before writing code or executing changes.
3. **Draft & review the spec** using `specs/TEMPLATE.md` before writing implementation code.
4. **Add automated regression tests** in `tests/` that cover every acceptance criterion in the spec.
5. **Implement the feature** using simple, safe, readable, and efficient C11 code that strictly follows the spec.
6. **Gate on the full regression suite**: A feature is only considered implemented when **all** new and existing automated regression tests pass (`make test` and `make ASAN=1 test`).
7. **Keep the spec as the source of truth**: If design changes are needed during implementation, update the spec first and keep code and tests aligned.
