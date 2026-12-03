# Device-model regression requirement

For changes to TPM, firmware, graphics, or other virtual devices, run the full
native Windows suite from the repository root before reporting compatibility:

`powershell -NoProfile -ExecutionPolicy Bypass -File scripts/test-windows.ps1`

The suite requires the preserved Google images and the separate installation
target. Missing artifacts are a failure, not a passing skipped integration test.
Keep the original-kernel root/init, NVRAM persistence, source/target isolation,
flash probe/read/protection/persistence, and installed dm-verity tests enabled.
Add new guest-visible device behavior to the regression suite as it is verified.
Passing this suite is not proof of a desktop, a complete installation, genuine
firmware signature enforcement, or hardware-backed TPM security.
