# TPM and Cr50

Current implementation: `src/cr50*.c` and `src/tpm_*.c`. Persistent
state and clear lifecycle behavior must remain separate from I2C transport.
