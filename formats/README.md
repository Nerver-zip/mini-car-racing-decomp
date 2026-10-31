# File format archaeology

The Asphalt Duell build under investigation has a confirmed fixed-size
`datfile.dat` index: 425 little-endian 32-bit offset/length pairs. The payload
types remain mostly unknown. See [the initial specification](datfile.md) and
its [evidence note](../analysis/evidence/datfile-reader.md).

This confirmation is build-specific. No eGames Mini Car Racing executable is
currently available for comparison. Keep later format support versioned and
add only fields and decoders supported by evidence and synthetic tests.

