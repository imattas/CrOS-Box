# Fresh original-installer run and direct boot

The original `chromeos-install` completed on a newly created, zero-filled 64 GiB
sparse target, `images/cros-box-fresh-20261117.img`. This target was created with
exclusive creation and was not populated by host-side partition copying or a
post-install retry. The existing `cros-box-installed.img` was not attached.

The recovery kernel and recovery filesystem were original Google artifacts.
Recovery ROOT-A was mounted read-only, with temporary writable runtime mounts
and the existing diagnostic `rdinit=/bin/sh` entry used to invoke the original
installer. The original AP image was attached using `--flash-readonly`; adding
that attachment fixes the missing input in the earlier installer runner.

The installer partitioned and copied the target, completed its original
post-install stage, printed its installation-complete message, and returned
`CROSBOX_INSTALL_RESULT=0` after guest `sync`. The original installer explicitly
ignored a failed GSC update. The installer run had no TPM engine attached. This
result does not establish GSC firmware setup, flash programming, or TPM-clear
firmware lifecycle correctness.

Both GPT copies validate and agree. KERN-A is enabled. KERN-A/B match the original
recovery KERN-B and ROOT-A/B match recovery ROOT-A, byte-for-byte. STATE exists.
The extracted installed kernel retains its original dm-verity configuration and
`init=/sbin/init`, without the recovery shell override.

The first installed-system boot created a separate native software TPM state at
`images/cros-box-fresh-20261117.img.tpm-v2`. Original userspace mounted its verified
root, reported `TPM ready`, initialized encrypted stateful storage, and reached
serial login. A second process boot using the same state reported the NVRAM system
key already populated and reached login without generating a replacement key or
formatting encrypted stateful storage. The graphical UI still exits.

Both installed boots use the diagnostic direct kernel loader and explicit native
TPM OS handoff. They do not execute firmware, perform GPT slot selection, enforce
firmware Verified Boot, or demonstrate a graphical desktop. This completes a
fresh original-installer run followed by direct-boot verification, not a complete
stock-equivalent Chromebook installation/first-boot experience.

## Reproduction

Use a new target name and new log prefixes for another run; creation refuses to
overwrite existing images. The installer will repartition its named target.

```powershell
python tools/create_disk.py images/cros-box-fresh-20261117.img --gib 64
python tools/install_guest.py --target images/cros-box-fresh-20261117.img --seconds 1800 --log-prefix logs/fresh-install-20261117
python tools/inspect_installed.py --disk images/cros-box-fresh-20261117.img --kernel-output images/fresh-20261117-kern-a-vmlinuz --report logs/fresh-20261117-boot-inputs.json
python tools/boot_installed_tpm.py --disk images/cros-box-fresh-20261117.img --kernel-file images/fresh-20261117-kern-a-vmlinuz --create-tpm --seconds 45 --log-prefix logs/fresh-20261117-first-boot
python tools/boot_installed_tpm.py --disk images/cros-box-fresh-20261117.img --kernel-file images/fresh-20261117-kern-a-vmlinuz --seconds 20 --log-prefix logs/fresh-20261117-repeat-boot
```

Exact VM arguments and guest installation commands are preserved beside each log.
`logs/fresh-20261117-boot-inputs.json` records GPT state, partition hashes, original
kernel configuration, and resolved boot arguments. The reproducibility manifest
hashes these evidence files. The permanent suite requires the fresh image, its
kernel, and TPM state; it verifies partitions and repeat boots but does not rerun
the destructive installation on every test pass.
The repeat-boot regression now also exercises the optional host-side GPT/signature
gate; see [its scope and limitations](signature-verification.md). This adds a
pre-launch check without changing the direct-loader nature of the experiment.

## Selecting another board's installer inputs

The installer runner accepts explicit `--recovery-image`, `--kernel`, and
`--flash-image` inputs so the recovery disk, boot kernel, and read-only AP
firmware can come from one board profile. `--flash-image` defaults to the
historical Gumboz AP only for the existing Zork reproduction command. For a
different board, supply its matching AP image explicitly and use a new target
path; the runner rejects a target that aliases any preserved source. An Atlas
installation, for example, must pair the Atlas Beta recovery, extracted Atlas
KERN-A, and Atlas AP package. This enables a source-matched install attempt;
it does not by itself execute firmware or establish normal-mode boot.
