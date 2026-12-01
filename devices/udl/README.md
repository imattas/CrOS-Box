# UDL / DisplayLink protocol component

`udl_transfer.c` and `udl_transfer.h` are source-backed host-side protocol
encoders. They do not provide a USB host controller, DisplayLink firmware, or
guest DRM attachment. The focused test is `tests/component/test_udl_transfer.c`.
