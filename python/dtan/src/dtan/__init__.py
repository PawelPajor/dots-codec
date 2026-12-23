# SPDX-License-Identifier: MIT OR Apache-2.0
# Copyright (c) 2026 Pawel Pajor

"""Reader and writer of DTAN streams, as specified in dots-stream."""

from ._composer import Composer
from ._reader import Decoder, Reader
from ._types import (
    MAX_VALUE,
    BlockRun,
    Cell,
    Clear,
    Code,
    EndOfFrame,
    Error,
    Event,
    Header,
    Position,
    TextRun,
    Version,
)
from ._writer import Writer

__all__ = [
    "MAX_VALUE",
    "BlockRun",
    "Cell",
    "Clear",
    "Code",
    "Composer",
    "Decoder",
    "EndOfFrame",
    "Error",
    "Event",
    "Header",
    "Position",
    "Reader",
    "TextRun",
    "Version",
    "Writer",
]
