# ChromeOS recovery version snapshot — 2026-12-04

The later all-board probe confirmed that Google serves Beta `16883.23.0`
archives for 45 boards, including all six in this earlier snapshot. It also
found a downloadable ChromeOS Flex Dev `16893.0.0` recovery. See the
[all-board recovery coverage register](all-board-coverage.md) for selected
builds and exact local hashes.

This records the newest public releases found during a read-only metadata check.
It separates Google's channel rollout announcements from per-board recovery
artifacts: a globally announced release does not prove that a recovery image
for every board has been published at that version.

Google announced Stable ChromeOS `16868.37.0` on December 2, 2026 and Beta
ChromeOS `16883.23.0` on December 1, 2026. See the [official Stable
announcement](https://chromereleases.googleblog.com/2026/12/stable-channel-update-for-chromeos.html)
and [official Beta announcement](https://chromereleases.googleblog.com/2026/12/beta-channel-update-for-chromeos.html).

The board pages on [cros.download](https://cros.download/recovery) showed
newest entries dated November 19 for these profiles when checked. The checked
catalog entries generally lagged the Google channel announcements. The table
records the latest board recovery entry shown there, with the known newer Nami
artifact listed separately.

| Board | Newest catalog recovery entry | Linux kernel | Artifact status in this workspace |
| --- | --- | --- | --- |
| Nami | Beta `16883.10.0` | `5.4.302-23889-g53878e86bcb0` | Beta `16883.23.0` image is already present and guest-tested; SHA-256 `61df07820402f72b49d4186c36b8ee0a9df8f289b09d4115b1b5dccc650ba24e`. |
| Volteer | Beta `16883.10.0` | `6.12.100-01501-g51b95a8c6ae3` | Beta `16883.10.0` image is present and guest-tested; SHA-256 `51897690d962532849615d133190f97ca641d140eedb91f1c2e403c78360ce27`. |
| Zork | Beta `16883.10.0` | `6.6.147-09792-gc3031f3e2ec6` | Current local stable recovery is older; do not infer it is at the latest board recovery. |
| Eve | Beta `16883.10.0` | `6.6.147-09792-gc3031f3e2ec6` | A Beta board image is listed; latest global Beta release availability for Eve is not established here. |
| Hatch | Beta `16883.10.0` | `5.15.213-24764-g3f8de2ac31cd` | A Beta board image is listed; latest global Beta release availability for Hatch is not established here. |
| Dedede | Beta `16883.10.0` | `6.1.180-17772-geb3617bbf7fb` | A Beta board image is listed; latest global Beta release availability for Dedede is not established here. |

Per-board recovery evidence: [Nami](https://cros.download/recovery/nami),
[Volteer](https://cros.download/recovery/volteer),
[Zork](https://cros.download/recovery/zork), [Eve](https://cros.download/recovery/eve),
[Hatch](https://cros.download/recovery/hatch), and
[Dedede](https://cros.download/recovery/dedede). cros.download links recovery
downloads to Google's servers; it is a third-party catalog, so verify every
download hash locally before using it.

## Use in CrOS-Box

Use the newest verified recovery artifact available for each chosen board, not
one assumed universal image version. For reproducible guest work, record the
board, channel/platform version, kernel release, recovery SHA-256, and extracted
kernel hash together. The existing Nami and Volteer guest checks use their
verified Beta images. This snapshot does not establish that all 144 catalogued
boards have a recovery artifact at `16883.23.0`, nor does it update or validate
any guest image.
