<!--
SPDX-License-Identifier: MIT OR Apache-2.0
Copyright (c) 2026 Pawel Pajor
-->

# dots-codec

Official readers and writers of the streams specified in
[dots-stream](https://github.com/PawelPajor/dots-stream/tree/0.3.0), in
many languages. The specification has two flavours:

- **DOTS**: blocks only.
- **DTAN** (dots annotated): blocks and text.

Each flavour comes with a validation suite
([DOTS](https://github.com/PawelPajor/dots-stream/blob/0.3.0/dots/validation-suite/README.md),
[DTAN](https://github.com/PawelPajor/dots-stream/blob/0.3.0/dtan/validation-suite/README.md))
of streams, each with the result a reader must give: `OK`, or an error
code and the offset of the error. Each port reads every case of its
flavour's suite and checks that it gives that result.

## DOTS ports

| Directory                   | Language   | [Status](STATUS.md) | Maintainer                                  | CI                                                                                                                                                                              |
|-----------------------------|------------|---------------------|---------------------------------------------|---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------|
| [c99/dots](c99/dots/)       | C99        | Pre-release         | [PawelPajor](https://github.com/PawelPajor) | [![c99](https://github.com/PawelPajor/dots-codec/actions/workflows/c99.yml/badge.svg?branch=main)](https://github.com/PawelPajor/dots-codec/actions/workflows/c99.yml)          |
| [cpp23/dots](cpp23/dots/)   | C++23      | Pre-release         | [PawelPajor](https://github.com/PawelPajor) | [![cpp23](https://github.com/PawelPajor/dots-codec/actions/workflows/cpp23.yml/badge.svg?branch=main)](https://github.com/PawelPajor/dots-codec/actions/workflows/cpp23.yml)    |
| [js/dots](js/dots/)         | Javascript | Prototype           |                                             | [![js](https://github.com/PawelPajor/dots-codec/actions/workflows/js.yml/badge.svg?branch=main)](https://github.com/PawelPajor/dots-codec/actions/workflows/js.yml)             |
| [python/dots](python/dots/) | Python     | Prototype           |                                             | [![python](https://github.com/PawelPajor/dots-codec/actions/workflows/python.yml/badge.svg?branch=main)](https://github.com/PawelPajor/dots-codec/actions/workflows/python.yml) |

## DTAN ports

| Directory                   | Language   | [Status](STATUS.md) | Maintainer                                  | CI                                                                                                                                                                              |
|-----------------------------|------------|---------------------|---------------------------------------------|---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------|
| [c99/dtan](c99/dtan/)       | C99        | Pre-release         | [PawelPajor](https://github.com/PawelPajor) | [![c99](https://github.com/PawelPajor/dots-codec/actions/workflows/c99.yml/badge.svg?branch=main)](https://github.com/PawelPajor/dots-codec/actions/workflows/c99.yml)          |
| [cpp23/dtan](cpp23/dtan/)   | C++23      | Pre-release         | [PawelPajor](https://github.com/PawelPajor) | [![cpp23](https://github.com/PawelPajor/dots-codec/actions/workflows/cpp23.yml/badge.svg?branch=main)](https://github.com/PawelPajor/dots-codec/actions/workflows/cpp23.yml)    |
| [js/dtan](js/dtan/)         | Javascript | Prototype           |                                             | [![js](https://github.com/PawelPajor/dots-codec/actions/workflows/js.yml/badge.svg?branch=main)](https://github.com/PawelPajor/dots-codec/actions/workflows/js.yml)             |
| [python/dtan](python/dtan/) | Python     | Prototype           |                                             | [![python](https://github.com/PawelPajor/dots-codec/actions/workflows/python.yml/badge.svg?branch=main)](https://github.com/PawelPajor/dots-codec/actions/workflows/python.yml) |

## Ports of 0.2

This port implements version 0.2 of the specification, before its split
into DOTS and DTAN. It is yet to be updated.

| Directory         | Language | [Status](STATUS.md) | Maintainer | CI                                                                                                                                                                              |
|-------------------|----------|---------------------|------------|---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------|
| [csharp](csharp/) | C#       | Prototype           |            | [![csharp](https://github.com/PawelPajor/dots-codec/actions/workflows/csharp.yml/badge.svg?branch=main)](https://github.com/PawelPajor/dots-codec/actions/workflows/csharp.yml) |

[Go](go/) and [Java](java/) are planned.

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
spec/         the specification (dots-stream), pinned to a tag
c99/dots/     C99 port of DOTS
c99/dtan/     C99 port of DTAN
cpp23/dots/   C++23 port of DOTS
cpp23/dtan/   C++23 port of DTAN
js/dots/      Javascript port of DOTS, built on c99/dots
js/dtan/      Javascript port of DTAN, built on c99/dtan
python/dots/  Python port of DOTS
python/dtan/  Python port of DTAN
csharp/       C# port, of 0.2
go/, java/    planned ports
docs/         the main page of the documentation, and its build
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
