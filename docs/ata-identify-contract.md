# ATA discovery capability contract — unfinished

The PIO input transport can now carry device data. It does not yet produce an
IDENTIFY response, and no original Link kernel has discovered this disk.

Reference: [T13/2161-D revision 5, ACS-3 working draft](https://read.seas.harvard.edu/cs161/2024/pdf/ata-atapi-8.pdf),
2013-10-28, sections 4.2, 4.4 and 7.12. Local bytes, title discrepancy and SHA-256
are recorded in `ata-reset-source-inventory.json`. This later draft is an explicit
research reference, not evidence of the physical Link SSD's compliance version.

IDENTIFY returns 512 bytes. The 48-bit feature entails more than READ/WRITE DMA
EXT and FLUSH CACHE EXT: its required command set also includes PIO, multiple,
verify and FUA operations. Word 80 makes a version-compliance claim; word 76 can
make a SATA-compliance claim. Those fields cannot be selected simply to steer
Linux into a convenient code path.

Current implementation has only DMA EXT reads/writes and flush in the ATA
executor. It lacks an IDENTIFY data producer, transfer-mode setting state and
the complete command set for a selected compliance profile. No capability bits
or physical SSD model/serial strings have been invented to hide these gaps.

The pinned Link `ata_dev_read_id` path uses PIO, validates device type, and may
request INITIALIZE DEVICE PARAMETERS for a reported version before ATA-4 or
missing LBA support. Therefore a blank version/capability block is not a valid
shortcut either. `ahci_qc_fill_rtf` consumes PIO E_Status from the received PIO
setup FIS. Source revision and hashes are in `link-ahci-boot-contract.md`.

Before attachment, select an explicit virtual disk contract, inventory its
required commands and mutable settings, then implement those behaviors and reset
rules together with IDENTIFY reporting. Derive capacity from the actual backend;
advertise no NCQ, caching, power-management or other optional feature until its
behavior exists. Keep this virtual disk identity distinct from the observed
SanDisk i100 and keep HM75 controller identity separate from disk capabilities.
