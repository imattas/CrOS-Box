# Eve EC resident program context and original userspace discovery

The opt-in Eve EC model now loads the original RO payload into separate program
memory and implements `GET_VERSION` from that context. Original `ectool hello`
completes successfully through `/dev/cros_ec`. Original flashrom detects the EC,
completes HELLO, obtains protocol packet sizes, then stops at the unsupported
GET_CMD_VERSIONS query for FLASH_INFO (`0x0010`). Installation is not complete.

## Implemented state and boundaries

`ec_version_load_ro` consumes the original NPCX boot header. The native caller
first requires the existing exact-image SHA-256 profile binding, then allocates
separate program memory. The loader validates the supported header anchor,
disabled CRC modes, supported SPI configuration, program base, image length,
Thumb entry address and matching reset vector. The original load is `0x226b0`
bytes (140976) at modeled program base `0x10088000`, entry `0x10088171`.
Bytes outside the loaded range are not modified by the loader. Native allocation
initializes its backing storage; this is not a claim about physical SRAM contents.

Unsupported headers, out-of-range lengths/entries and overlapping source/context
buffers fail without modifying the context. Enabled CRC checking is rejected;
no verification-success flag is invented. The exact-image hash guard is provenance
binding, not cryptographic firmware signature enforcement.

The resulting RO context retains its own original program bytes. Version replies
read active metadata there and inactive metadata from mapped flash, validating
the original cookies and retaining unused reply bytes. See the
[pinned contract and source references](eve-ec-version-contract.md).
No version text is hardcoded into the model. Changed active flash bytes do not
change the resident version until another program load occurs.

This is a model of program loading and the host-command contract, **not execution
of the original EC CPU or startup sequence**. Native startup logs that distinction.
The original header source establishes initial RO loading; the model does not
perform a later RO-to-RW jump. RW version handling is tested with an explicitly
loaded host-side fixture only. Guest reset, sysjump, flash erase/write, firmware
signature validation and warm platform-reset behavior remain unsupported.

## Tests and evidence categories

- Component correctness: native tests cover successful loading and exact memory
  effects, length boundaries, invalid headers, overlapping buffers, invalid
  context, unsupported commands, all unsupported command versions, unchanged
  state on rejection, inactive cookies, string truncation and retained bytes.
- Original-code comparison: 36 RO/RW cases execute original unmodified Thumb
  handlers and compare all 248 reply backing bytes with the native model.
  The RO loader also consumes the actual original header in every native case.
  The RW fixtures do not claim an implemented native image transition.
- Guest integration: `test_ec_userspace_original.py` boots the original Eve kernel
  and verified root filesystem with a diagnostic shell, then executes the original
  ectool and flashrom binaries. It requires successful ectool HELLO, flashrom's
  real HELLO response, EC discovery, and native GET_VERSION publication. It checks
  the exact next unsupported query and unchanged kernel/image/AP/EC hashes.
- Functional completion: neither firmware updating, finalized installation,
  original EC firmware execution nor graphical login is demonstrated.

The userspace regression is a diagnostic shell boot, separate from the normal
original-init regression. Its expected host exit is 1 at the explicit unsupported
query; that exit is not described as a successful flashrom operation. The original
normal-init EC path still has its independent alternate-mode `0x0117` stop.

The native unit test, original-code comparison and original-userspace regression
are included in the Windows build/regression scripts. The complete native Windows
suite finished with exit 0 and its final success marker. Both Gumboz serial-login
logs contain original init, dm-verity, TPM-ready and login markers. Eve console
interaction passed; STRAP0 and ASF01 stop regressions remain intact. Clang static
analysis reported no diagnostics for the new model. Exact commands, source and
log hashes are recorded in [the evidence manifest](eve-ec-version-native-evidence.json).

## Next dependency

Subsequent [FLASH_INFO implementation](eve-ec-flash-info.md) advances the same
original flashrom diagnostic through geometry discovery to GET_CHIP_INFO. The
version-stage results above retain their original validation scope.

Derive FLASH_INFO discovery/version masks and geometry from the two original
handlers and matching NPCX flash implementation. Only report capabilities whose
command behavior and backing-store geometry are coherent. Read/write protection,
erase/program state and reset semantics must precede successful firmware updates.
The renderer dependency, STRAP0, ASF01 and authentic firmware handoff are unchanged.
