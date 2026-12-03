# UDL USB peripheral feasibility boundary

## Source pin and verified host-driver contract

This audit uses upstream Linux v6.6, pinned to commit
[`ffc253263a1375a65fa6c9f62a893e9767fbebfa`](https://github.com/torvalds/linux/tree/ffc253263a1375a65fa6c9f62a893e9767fbebfa/drivers/gpu/drm/udl).
The source is public Linux driver code, not a DisplayLink firmware
specification.

The pinned driver establishes these host-side facts:

* `udl_drv.c` matches vendor ID `0x17e9` and interface class/subclass/protocol
  `0xff/0x00/0x00`. It intentionally does not match a product ID because
  DisplayLink products have unique PIDs.
* `udl_main.c` requests vendor descriptor type `0x5f`, descriptor index zero,
  with a 256-byte buffer. It recognizes descriptor version 1.0 and reads the
  optional little-endian `max_area` key `0x0200`. Unrecognized descriptor
  contents are logged, but are not fatal to this driver's parser.
* Initialization selects the standard channel with vendor OUT request
  `0x12`, `wValue = 0`, `wIndex = 0`, and the exact 16-byte payload already
  recorded by `udl_transfer.c`.
* Render URBs use bulk OUT endpoint number 1. The driver's URB size limit is
  a host buffer bound (`PAGE_SIZE * 16 - 512`), not evidence of the physical
  endpoint's `wMaxPacketSize` or the device's display-memory size.
* `udl_modeset.c` reads EDID one byte at a time with vendor IN request `0x02`,
  request type `0xc0`, `wValue = byte_offset << 8`, `wIndex = 0xa1`, and a
  two-byte response; the driver consumes response byte 1. These bytes come
  from the connected display/device and are not fixed by the driver.
* On USB reset-resume, `udl_drv.c` reselects the standard channel before DRM
  mode-config resume. The driver does not publish a general device reset value
  or register reset image.

## Why this does not yet support a virtual peripheral

The source describes what Linux sends and which returned EDID byte it reads;
it does not define the physical device's complete USB device/configuration/
interface/endpoint descriptors, vendor descriptor values, or actual EDID.
The generic driver match deliberately leaves product IDs open, so choosing one
device identity and descriptor set would require evidence for a specific
DisplayLink model.

More importantly, the driver emits register-write, modeset, and pixel-update
streams to bulk endpoint 1 but receives no device status or scanout data from
that endpoint. A successful URB completion only establishes host-controller
transfer completion. It does not establish that a virtual DisplayLink ASIC
accepted a command, updated its framebuffer, or scanned pixels out. The
client-side encoder in this repository establishes byte construction, not
the ASIC's internal address map, framebuffer capacity, command validation,
register reset values, or display effects.

Returning made-up descriptors, EDID bytes, command acknowledgements, memory
effects, or reset state would therefore fabricate the device behavior this
project is trying to establish. No peripheral model or focused peripheral
test was added in this pass. Existing UDL transfer encoders remain host-side
components only; no guest USB discovery, `/dev/dri`, scanout, or desktop
support is claimed.

## Evidence needed to resume

For a specific model, obtain a reproducible, read-only capture or an
authoritative public specification containing:

1. Complete USB device, configuration, interface, and endpoint descriptors,
   including endpoint direction/type and packet size.
2. The exact type `0x5f` vendor descriptor returned by that model.
3. Its vendor control-request behavior and the relationship between USB reset,
   channel selection, and display state.
4. The bulk command effects and framebuffer address/capacity rules needed to
   validate that a successful transfer changes scanout state.
5. EDID behavior for a known connected monitor, or an explicitly modeled
   monitor source whose bytes are independently established.

Until that evidence exists, the practical development boundary is the existing
host-side UDL encoder and transport primitive. Integrating a device model into
a USB host controller should wait for a model-specific peripheral contract.
