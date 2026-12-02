# Spec-Driven Development Rules

This repository follows **Spec-Driven Development (SDD)**. No new feature, module, or public API change may be implemented without a clear, specific specification in `specs/`.

## Spec Location & Naming
- Store all specifications under `specs/` at the repository root.
- Name spec files sequentially by topic: `specs/NNN-<feature-name>.md` (e.g., `specs/001-error-handling.md`, `specs/002-connection.md`, `specs/003-query-builder.md`).

## Specificity Requirements
Every spec **must** be concrete and unambiguous. Avoid vague descriptions; explicitly specify:
1. **Scope & Non-Goals**: What is included and what is explicitly out of scope.
2. **Exact Public API**: Concrete C11 types, structs, enums, macros, and function signatures (including `const` qualifiers, pointer nullability, and return types).
3. **Behavior & Invariants**: Step-by-step expected behavior, generated SQL format (when applicable), parameter binding rules, and state transitions.
4. **Memory & Resource Ownership**: Who allocates and who frees every resource, plus behavior on `NULL`, empty inputs, and repeated destroy/close calls.
5. **Error Handling**: Every failure condition mapped to its exact `csqlite_status` error code.
6. **Acceptance Criteria & Test Cases**: Specific, verifiable unit test scenarios covering happy paths, boundary conditions, and error paths.

## Workflow
1. **Draft & review the spec** before writing implementation code.
2. **Implement strictly against the spec** — do not invent undocumented public APIs or silent behavior.
3. **Write tests that directly verify every acceptance criterion** in the spec.
4. **Keep the spec as the source of truth**: if design changes are needed during implementation, update the spec first and reflect the change in code and tests.
