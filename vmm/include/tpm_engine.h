#ifndef CROS_TPM_ENGINE_H
#define CROS_TPM_ENGINE_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <wchar.h>
#define TPM_ENGINE_MAX_MESSAGE 2048
/* Reference core is process-global: exactly one engine, serialized calls. */
bool tpm_engine_open(const wchar_t *path, bool create);
bool tpm_engine_reset(void);
void tpm_engine_close(void);
bool tpm_engine_execute(void *context, const uint8_t *command, size_t command_size,
                        uint8_t *response, size_t *response_size);
#endif
