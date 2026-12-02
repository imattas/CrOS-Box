# UDL / DisplayLink protocol component

`udl_transfer.c` and `udl_transfer.h` provide source-backed host-side protocol
encoders plus a bounded owner-supplied USB bulk transport. The transport chunks
already encoded commands according to owner-provided endpoint geometry and
propagates the first submission failure; it does not provide a USB host
controller, DisplayLink firmware, or guest DRM attachment. The focused test is
`tests/component/test_udl_transfer.c`.
