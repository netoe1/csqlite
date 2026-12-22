# Versioning and Git Tag Guidelines

## Semantic Versioning

Version tags follow **Semantic Versioning** with a leading `v`:

```text
vMAJOR.MINOR.PATCH
```

- `0.x.x` — initial development phase where the public API may still evolve before `v1.0.0`.
- `MAJOR` — incompatible public API changes.
- `MINOR` — backward-compatible new features or modules.
- `PATCH` — backward-compatible bug fixes and small improvements.

### Pre-Release Suffixes
Use pre-release suffixes for experimental or testing milestones before promoting a stable release:
- `v0.1.0-alpha.1` (early testing; increment to `-alpha.2`, etc. as needed)
- `v0.1.0-beta.1` (feature-complete testing before release)
- `v0.1.0-rc.1` (release candidate)

## Annotated Tags Only

Always create **annotated tags** (`git tag -a`) for versions — never lightweight tags — so Git records the tagger, timestamp, and English release description:

```bash
git tag -a v0.1.0-alpha.1 -m "Initial alpha release (Phases 0-5, Specs 001-011)"
```

## Pre-Tag Checklist

Before creating any version tag:
1. Ensure the working tree is clean (`git status -s` produces no output).
2. Verify all automated regression tests pass cleanly with zero warnings under both default and sanitizer builds (`make test` and `make ASAN=1 test`).
3. Ensure all release commits are pushed to `origin main` before (or alongside) pushing the tag.

## Tag & Release Workflow

1. Create the annotated tag locally on `HEAD`:
   ```bash
   git tag -a <tag> -m "<short English summary>"
   ```
2. Verify the tag message locally:
   ```bash
   git tag -n
   ```
3. Push the tag explicitly (plain `git push` does **not** push tags):
   ```bash
   git push origin <tag>
   ```
4. *(Optional)* Draft a **GitHub Release** pointing to the pushed tag. For `-alpha`, `-beta`, or `-rc` tags, check **"Set as a pre-release"**.

### Rules & Corrections
- Only create or push tags when explicitly requested by the user.
- If a tag must be corrected before wider publication:
  ```bash
  git tag -d <tag>
  git push origin :refs/tags/<tag>
  ```
