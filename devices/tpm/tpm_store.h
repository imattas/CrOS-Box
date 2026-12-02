#ifndef CROS_TPM_STORE_H
#define CROS_TPM_STORE_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <wchar.h>

/* Windows host storage only; no controller or Cr50 protocol knowledge.
 * Initialize to zero. One exclusive handle remains open until close. */
struct tpm_store {
    void *handle;
    uint8_t *data;
    uint32_t size;
    bool manufactured, fault;
};
bool tpm_store_open(struct tpm_store *, const wchar_t *, uint32_t, bool create);
bool tpm_store_commit(struct tpm_store *, bool finish_manufacture);
void tpm_store_close(struct tpm_store *);
bool tpm_host_random(void *, size_t);
#endif
