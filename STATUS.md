<!--
SPDX-License-Identifier: MIT OR Apache-2.0
Copyright (c) 2026 Pawel Pajor
-->

# Port status

Each port the [README](README.md) lists, under DOTS ports or DTAN
ports, is in one of these states.

| Status      | Meaning                                                                 |
|-------------|-------------------------------------------------------------------------|
| Planned     | No implementation yet.                                                  |
| Prototype   | No maintainer yet.                                                      |
| Pre-release | Has a maintainer.                                                       |
| Release     | Used in other projects for some time. The author decides when.          |
| Deprecated  | Can be used, but support ends on a date set when it becomes deprecated. |
| End of life | No support from the author any more. The source is kept for reference.  |

```mermaid
stateDiagram-v2
    direction TB
    Planned --> Prototype
    Prototype --> PreRelease
    PreRelease --> Release
    Release --> Deprecated
    Deprecated --> EndOfLife
    Prototype --> EndOfLife
    PreRelease --> EndOfLife
    PreRelease --> Prototype
    EndOfLife --> Prototype

    PreRelease: Pre-release
    EndOfLife: End of life
```
