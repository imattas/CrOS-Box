# Latest Beta graphics package scan (2026-12-04)

Read-only inspection of the official Google ChromeOS Beta 16883.23.0 recovery
images for Coral, Dedede, Grunt, Nissa, Octopus, and Volteer. The images were
downloaded from Google, SHA-256 hashed, and inspected by board partition. Grunt
was also used in a separate read-only guest probe documented below; the other
five images were not booted.

| Board | Recovery ZIP SHA-256 | Raw image SHA-256 | KERN-A SHA-256 | ROOT-A SHA-256 | Kernel release |
| --- | --- | --- | --- | --- | --- |
| Coral | `975cf3180df5738297622e3dd4384a3918334ec31d261e9b8c711613d4bf3fe3` | `3cc537e9288513d5c74e0884b36123ea79f15ba7275543624796022130fd0fcc` | `8bc65dbf072320e7fa0f5059c8659dad8ed85499f0c5479ee5cfd2859bf5f25d` | `0320b1d5a3d7d7f3818a9e94b010dd62db5c89f98de0f3dcdf77f479d9c4b0a7` | `5.10.262-26501-g1588f1800042` |
| Dedede | `7adcf639e0a954beb42c1d587e70fa8728e62829b10dff5416f8cdda2632608c` | `ad071b173089fcc8996688775dfe3f6aadb75282db5ec5d182825e2e614a2f1c` | `5eff07f3bbc853ea01fabf52a38434b8accecd78cffb36240ee608c35dd074e1` | `49881af60c8269e22f5635cd69e469d6ef3523a8a166284171b223912f9a962a` | `6.1.180-17772-geb3617bbf7fb` |
| Grunt | `d4ef7cd49ed527a842c951264043dd32d8fb486ffbf09da5b7b6799390553a9f` | `5cfc26a75556b9d2a86f6baf44b3c6c541b9cbcca7b096d4f99652748f18c0d3` | `d8824699f6841a1ab34f895c770a657ba88cc3ec69f141eaac2d8e6274d2ef90` | `436cf9d360c12fcaa105b807af25f6b65997465708cce7d933a015aa0b6757e0` | `5.10.262-26501-g1588f1800042` |
| Nissa | `acf139875e6f934536207940724879f7b1606132e9d9f0afcaeed5533f89fe57` | `79564ef321c3171b358cd0d942465ddf04c73f649b0a001d5454f519b00057af` | `e86aa6697db9d6ae60779b8e7eca171ad2c9c4ebf3b80c6ec6e7e30f8fad07c3` | `a2e651e33d1cf4cf45c3d0b8424f2105b1a8919418aa2a17efd26e29defb8095` | `6.6.147-09792-gc3031f3e2ec6` |
| Octopus | `b9ec41c4271fddf62cba6bcc1d5e6e49acf0162f739125661cf2cbc16618d822` | `9a27066414ec6f345b1a50ff9d231ab7b0365b28d1a7e01424f575348a7173f1` | `28ef9fbd1877c9befda594b99ce12ffeed73c540a7ff4128967b707aa5cbba41` | `3cc1ef9470cfe47c3803c438c2dc560334bacc04a3f2c2556155ce62bc0138a3` | `5.15.213-24764-g3f8de2ac31cd` |
| Volteer | `c761aa818ab055dbe28eee7b753a854c0f50a2f363926b3d14895060e6fe1ffc` | `346cf3c76541feba3d0995c45427bced928aa21da23971ad6254dd03ba3579eb` | `bb9b5a6c23ddf48a2b16666f697fbb01153012af2d05d9505d74b5140cf5d0eb` | `a69aaba940110b22cfedb819efcb912ff6dee2a342ee63cfb3276cf912135b97` | `6.12.100-01501-g51b95a8c6ae3` |

The ZIPs are Google-hosted recovery images:

- [Coral Beta 16883.23.0](https://dl.google.com/dl/edgedl/chromeos/recovery/chromeos_16883.23.0_coral_recovery_beta-channel_CoralMPKeys-v28.bin.zip)
- [Dedede Beta 16883.23.0](https://dl.google.com/dl/edgedl/chromeos/recovery/chromeos_16883.23.0_dedede_recovery_beta-channel_DededeMPKeys-v59.bin.zip)
- [Grunt Beta 16883.23.0](https://dl.google.com/dl/edgedl/chromeos/recovery/chromeos_16883.23.0_grunt_recovery_beta-channel_GruntMPKeys-v14.bin.zip)
- [Nissa Beta 16883.23.0](https://dl.google.com/dl/edgedl/chromeos/recovery/chromeos_16883.23.0_nissa_recovery_beta-channel_NissaMPKeys-v76.bin.zip)
- [Octopus Beta 16883.23.0](https://dl.google.com/dl/edgedl/chromeos/recovery/chromeos_16883.23.0_octopus_recovery_beta-channel_OctopusMPKeys-v39.bin.zip)
- [Volteer Beta 16883.23.0](https://dl.google.com/dl/edgedl/chromeos/recovery/chromeos_16883.23.0_volteer_recovery_beta-channel_VolteerMPKeys-v15.bin.zip)

## Findings

Coral, Dedede, Nissa, Octopus, and Volteer list i915 and UDL as built-in. Grunt
lists AMDGPU and UDL as built-in. Coral, Dedede, Grunt, and Nissa also have
`evdi` as a ROOT-A module; Octopus and Volteer list EVDI as built-in. The
embedded initramfs scans found no GPU modules or GPU firmware: Coral had 1,433
entries, Dedede 4,876, Grunt 1,426, Nissa 4,929, Octopus 1,461, and Volteer
4,837. This does not prove every possible firmware loading path is absent, but
there is no initramfs GPU module/firmware path in these images.

Dedede, Nissa, Octopus, and Volteer have no standalone DRI driver `.so` in
ROOT-A. Coral has no DRI renderer in Beta 16883.23.0 (its older Stable image is
a separate profile with an i965 DRI driver). These ROOT-A images contain
various Chrome EGL/GLES, GBM, Intel Vulkan, or `libvirglrenderer` packages, but
that does not establish a matching DRI renderer for ChromeOS login. Octopus has
five ROOT-A i915 firmware files, including the GLK DMC and GuC blobs requested
by its `modules.builtin.modinfo`; its Stable 16868.29.0 package has the same
firmware availability. Dedede has no `/lib/firmware/i915` files. Neither has
the early initramfs payload. These scans did not find a VirtIO GPU kernel
driver.

Grunt is the strongest AMD package candidate in this set: ROOT-A has
`radeonsi_dri.so` and `libvulkan_radeon.so`, and its kernel ELF contains the
Stoney AMDGPU firmware blobs. This is package evidence only; the guest probe
below establishes the next runtime boundary.

Octopus is the best documented i915 firmware package in this scan, but its
ROOT-A lacks a DRI renderer. Grunt is the most actionable AMDGPU integration
target, but it stops before AMDGPU initialization completes. None demonstrates
`/dev/dri`, frecon monitor detection, or graphical login.
See also [Nissa's earlier Beta audit](nissa-16883.23-beta-audit.md) and the
[all-board recovery coverage register](all-board-coverage.md).

## Grunt original-kernel guest probe

The original Grunt KERN-A was booted against its read-only Beta image with the
Stoney PCI model. The original AMDGPU driver matched `1002:98e4`, enumerated its
Stoney IP blocks, and stopped at the indexed fuse read `BAR5+0x604` after the
guest selected index `0xc0014044`. The register value is unknown and remains
unsupported. The diagnostic VM ended before driver initialization, `/dev/dri`,
or userspace; Cr50 I²C also failed independently with `-121`. Full trace and
boot parameters are in [the Grunt guest probe record](grunt-16883.23-amdgpu-probe.md).
