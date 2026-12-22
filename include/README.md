# `include/`

Header root passed to the compiler via `-Iinclude`.

| Directory | Purpose |
| :--- | :--- |
| [`csqlite/`](csqlite/README.md) | Public C11 API headers for consumers of `libcsqlite.a`. Zero dependency on `<sqlite3.h>`. |
| `console-logger/` | Vendored third-party portable logger used **only** by the automated test runner in [`../tests/`](../tests/README.md). Governed by its own [`console-logger/LICENSE`](console-logger/LICENSE). |

To use `csqlite` in an application, include the single umbrella header:

```c
#include "csqlite/csqlite.h"
```

See [`../docs/USAGE.md`](../docs/USAGE.md) for compile and link instructions.
