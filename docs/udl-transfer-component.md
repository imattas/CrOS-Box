# UDL transfer component

CrOS-Box now contains a standalone DisplayLink UDL 16-bit extended run-length
encoder in `devices/udl/udl_transfer.c`. It follows the pinned ChromiumOS Linux
`drivers/gpu/drm/udl/udl_transfer.c` contract: the command begins with `AF 6B`,
uses a three-byte device address, carries a command-pixel count and raw-span
count, encodes RGB565 pixels big-endian, and represents a repeated run with a
run-length-minus-one byte.

The API encodes one complete line of at most 255 pixels into caller-owned
memory. It accepts the driver's 16-bpp and 32-bpp input forms, checks output
capacity and device-address overflow, and has no USB side effects. Tests cover
exact bytes, RGB565 conversion, repeated runs, malformed formats, short output
buffers, pixel-count bounds, and address overflow.

The same component parses the UDL vendor descriptor used by the pinned driver:
descriptor type `0x5f`, version `1.0`, bounded key/length/value records, and the
little-endian `0x0200` `max_area` field. Malformed lengths fail atomically;
well-formed foreign descriptors are reported as unrecognized, matching the
driver's permissive probe behavior.

It also builds the driver's standard-channel USB control request (`0x40`,
vendor OUT, request `0x12`, value/index zero, and the pinned 16-byte payload).
This is request construction only; no USB transfer is submitted.

The component also constructs the pinned driver's four-byte video-register
command (`AF 20 register value`) and the source-defined blank modes for
register `0x1f`: on (`0x00`), blanked (`0x01`), VSYNC-off (`0x03`), HSYNC-off
(`0x05`), and powerdown (`0x07`). Short buffers and invalid modes fail without
claiming that a display state changed. USB submission and DRM attachment
remain outside this component.

The same source defines a complete 16-bpp modeset sequence. The component now
encodes its register lock, framebuffer bases, LFSR timing registers, active
dimensions, pixel clock, blank-on/unlock, and required one-pixel dummy copy.
Timing ordering, 16-bit limits, clock conversion, output capacity, and address
arithmetic are validated before any output is committed. This is still a
protocol encoder only: it does not submit USB traffic or claim a live display.

This is component evidence only. The VM still has no USB host controller,
DisplayLink device descriptor, bulk endpoint, or UDL DRM attachment. The
encoder therefore does not claim UDL initialization, `/dev/dri`, scanout, or a
graphical login. Those require a separately evidenced USB transport contract.
