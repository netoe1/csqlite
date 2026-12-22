# `tmp/`

Local scratch playground for manual experiments with `csqlite`. Keeping experimental `main()` files here avoids collisions with the root [`../Makefile`](../Makefile) wildcards (`src/*.c` and `tests/*.c`).

## Contents

| File | Description |
| :--- | :--- |
| [`main.c`](main.c) | Experimental entry point for testing `csqlite` features from scratch. |
| `test.db.example` | Sample SQLite database file used as reference during local tests. |

## Compile & Run

From the repository root (after building the library with `make`):

```bash
# Default build
gcc -std=c11 -Wall -Wextra -Iinclude tmp/main.c build/default/libcsqlite.a -lsqlite3 -o tmp/app && ./tmp/app

# AddressSanitizer + UndefinedBehaviorSanitizer build
make ASAN=1 lib
gcc -std=c11 -Wall -Wextra -fsanitize=address,undefined -g -Iinclude tmp/main.c build/asan/libcsqlite.a -lsqlite3 -o tmp/app && ./tmp/app
```

> **Path tip:** Relative database paths (like `"test.db"`) are resolved from the directory where you execute the binary (`pwd`). Use `"tmp/test.db"` or `":memory:"` in `csqlite_connect()` when running from the repository root.

## Inspecting a Database with `sqlite3`

```bash
sqlite3 tmp/test.db ".tables"
sqlite3 tmp/test.db ".schema"
sqlite3 -header -column tmp/test.db "SELECT * FROM users;"
```

## Notes
- Avoid committing temporary `.db` files or compiled scratch binaries (`tmp/app`).
- For complete walkthroughs and API reference, see [`../docs/USAGE.md`](../docs/USAGE.md).
