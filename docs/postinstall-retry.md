# Original post-install retry

The preserved installation target initially had priority zero for KERN-A/B/C.
The original installer had copied the partitions, then rolled back KERN-A's GPT
attributes when its firmware updater could not probe the virtual SPI controller.
Directly loading KERN-A did not demonstrate that firmware could select it.

After the SPI implementation became available, the original Gumboz firmware updater
was retested with `--mode=recovery` against `--flash-readonly images/gumboz-stock-ap.bin`.
It read the AP image, checked compatibility, and returned zero. The current and
requested firmware images matched. This is a same-image update result, **not proof
of flash programming**, and the log still contains write-protection warnings.

The failed post-install stage was then retried, without repartitioning the target:

- Boot the original recovery kernel with the recovery image read-only and the
  existing installed image attached as the writable second NVMe device.
- Mount recovery ROOT-A and installed ROOT-A read-only. Mount the installed STATE
  partition at the recovery chroot's `/mnt/stateful_partition`.
- Provide temporary `/tmp`, `/run`, and `/var`, plus the real guest `/dev`, `/sys`,
  and `/proc`. Attach the original AP image read-only.
- Execute the installed original `/postinst` wrapper with `IS_INSTALL=1`,
  `/dev/nvme1n1p3`, and `--bios secure`. The wrapper runs the original `cros_installer`.
- Wait for the post-install return code and guest `sync` before stopping the VM.

The exact host arguments are in `logs/postinst-retry-command.json` and guest commands
in `logs/postinst-retry-commands.sh`. This diagnostic run used no TPM engine;
Cr50/GSC setup failed and the original installer explicitly treated that failure
as nonfatal. No fake-success device response was supplied.

Observed result: `ChromeosChrootPostinst complete`, `CROSBOX_POSTINST_RESULT=0`.
Both GPT copies agree and have valid CRCs. KERN-A changed to priority 1, tries 6,
successful 1. KERN-B/C remain priority 0, tries 15, successful 0. The successful bit
was set by the installer; it is **not evidence of a firmware-selected boot**.
The unchanged original kernel and root partition hashes are checked separately.

Evidence files:

- `logs/nvram-updater-readonly.log`: isolated original updater result.
- `logs/postinst-retry.log`: complete post-install retry output.
- `logs/postinst-gpt-before.json`, `logs/postinst-gpt-after.json`: decoded GPT state.
- `logs/postinst-gpt-before-head.bin`, `logs/postinst-gpt-before-tail.bin`: saved
  original metadata sectors before the retry.
- `logs/native-suite-postinst.log`: subsequent native Windows regression run.

This completes the previously failed post-install stage on the preserved target.
It does not establish a fresh end-to-end installer run, real firmware execution,
kernel signature enforcement, GSC firmware compatibility, or a working desktop.
The subsequent [fresh installation experiment](fresh-installation.md) adds the
read-only flash attachment and completes the original installer on a new target.
Its first and repeat boots are still diagnostic direct kernel boots.
