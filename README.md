<!--
SPDX-License-Identifier: MIT OR Apache-2.0
Copyright (c) 2026 Pawel Pajor
-->

# dots-codec

Official readers and writers of DOTS streams, as specified in
[dots-stream](https://github.com/PawelPajor/dots-stream), in many
languages.

The specification comes with a
[validation suite](https://github.com/PawelPajor/dots-stream/blob/main/validation-suite/README.md)
of streams, each with the result a reader must give: `OK`, or an error
code and the offset of the error. Each port reads every case and checks
that it gives that result.

## Ports

| Directory         | Language   | [Status](STATUS.md) | Maintainer                                  | CI                                                                                                                                                                              |
|-------------------|------------|---------------------|---------------------------------------------|---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------|
| [c99](c99/)       | C99        | Pre-release         | [PawelPajor](https://github.com/PawelPajor) | [![c99](https://github.com/PawelPajor/dots-codec/actions/workflows/c99.yml/badge.svg?branch=main)](https://github.com/PawelPajor/dots-codec/actions/workflows/c99.yml)          |
| [cpp23](cpp23/)   | C++23      | Pre-release         | [PawelPajor](https://github.com/PawelPajor) | [![cpp23](https://github.com/PawelPajor/dots-codec/actions/workflows/cpp23.yml/badge.svg?branch=main)](https://github.com/PawelPajor/dots-codec/actions/workflows/cpp23.yml)    |
| [python](python/) | Python     | Prototype           |                                             | [![python](https://github.com/PawelPajor/dots-codec/actions/workflows/python.yml/badge.svg?branch=main)](https://github.com/PawelPajor/dots-codec/actions/workflows/python.yml) |
| [csharp](csharp/) | C#         | Prototype           |                                             | [![csharp](https://github.com/PawelPajor/dots-codec/actions/workflows/csharp.yml/badge.svg?branch=main)](https://github.com/PawelPajor/dots-codec/actions/workflows/csharp.yml) |
| [js](js/)         | Javascript | Prototype           |                                             | [![js](https://github.com/PawelPajor/dots-codec/actions/workflows/js.yml/badge.svg?branch=main)](https://github.com/PawelPajor/dots-codec/actions/workflows/csharp.yml)         |
| [go](go/)         | Go         | Planned             |                                             |                                                                                                                                                                                 |
| [java](java/)     | Java       | Planned             |                                             |                                                                                                                                                                                 |

More languages follow, in order of demand. Each port has its own version
and release tags, independent of the version of the specification.

Other implementations of DOTS are welcome. Anyone may implement DOTS
without asking; see
[GOVERNANCE.md](https://github.com/PawelPajor/dots-stream/blob/main/GOVERNANCE.md)
in the specification.

## Documentation

The documentation of every port is at
<https://pawelpajor.github.io/dots-codec/>, built from `main`. To build
it, with [CMake](https://cmake.org) and [Doxygen](https://www.doxygen.nl),
from the repository root:

```sh
cmake -P docs/build.cmake   # writes build/site/index.html
```

## Repository layout

```
spec/        the specification (dots-stream), pinned to a tag
c99/         C99 port, one directory per flavour
cpp23/       C++23 port
python/      Python port
csharp/      C# port
docs/        the main page of the documentation, and its build
```

Clone with `git clone --recurse-submodules`, or run
`git submodule update --init` after cloning.

## Contributing and security

[CONTRIBUTING.md](CONTRIBUTING.md) says how changes are made. Report
vulnerabilities privately, as [SECURITY.md](SECURITY.md) describes.

## Licence

The code is licensed under either of

- MIT licence ([LICENSE-MIT](LICENSE-MIT))
- Apache License, Version 2.0 ([LICENSE-APACHE](LICENSE-APACHE))

at your option (`MIT OR Apache-2.0`).

The specification under `spec/`, including its examples, stays under CC
BY 4.0, its own licence.

Unless you explicitly state otherwise, any contribution you
intentionally submit for inclusion in this repository, as defined in the
Apache-2.0 licence, is dual-licensed as above, without any additional
terms or conditions.

---

<a href="https://github.com/PawelPajor/dots-stream/blob/main/logo/README.md">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="https://raw.githubusercontent.com/PawelPajor/dots-stream/main/logo/dots-logo-dark.svg">
    <img alt="Logo" src="https://raw.githubusercontent.com/PawelPajor/dots-stream/main/logo/dots-logo-light.svg">
  </picture>
</a>
