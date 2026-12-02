#include <setjmp.h>
#include <string.h>
#include <limits.h>
#include "Platform.h"
#include "tpm_engine.h"
#include "tpm_store.h"
_Static_assert(MAX_COMMAND_SIZE == TPM_ENGINE_MAX_MESSAGE, "Rebuild with the CrOS-Box TPM profile");
_Static_assert(MAX_RESPONSE_SIZE == TPM_ENGINE_MAX_MESSAGE, "TPM response profile mismatch");

static struct tpm_store store;
static bool enabled, fault;
extern jmp_buf s_jumpBuffer; /* upstream _plat__Fail trap, serialized entry only */

static bool ready(void) { return store.handle && enabled && !fault && !store.fault; }
static bool range(unsigned offset, unsigned count)
{
    if (!ready() || offset > store.size || count > store.size - offset) {
        fault = true;
        return false;
    }
    return true;
}

/* Replace upstream Entropy.c: no rand(), deterministic seed, or fallback. */
int32_t _plat__GetEntropy(unsigned char *out, uint32_t amount)
{
    if (fault || amount > INT32_MAX || !tpm_host_random(out, amount)) {
        fault = true;
        return -1;
    }
    return (int32_t)amount;
}

/* Replace upstream NVMem.c. The host API owns the handle, including over reset. */
int _plat__NVEnable(void *parameter, size_t size)
{
    (void)parameter; (void)size;
    enabled = store.handle && !fault && !store.fault;
    return enabled ? 0 : -1;
}
void _plat__NVDisable(void *parameter, size_t size)
{
    (void)size;
    if (parameter) fault = true; /* never truncate or remanufacture existing state */
    enabled = false;
}
void _plat__NvErrors(int recoverable, int unrecoverable)
{ if (recoverable || unrecoverable) fault = true; }
int _plat__GetNvReadyState(void) { return ready() ? NV_READY : NV_WRITEFAILURE; }
int _plat__NvMemoryRead(unsigned offset, unsigned count, void *data)
{
    if (!range(offset, count) || (!data && count)) { fault = true; return FALSE; }
    if (count) memcpy(data, store.data + offset, count);
    return TRUE;
}
int _plat__NvMemoryWrite(unsigned offset, unsigned count, void *data)
{
    if (!range(offset, count) || (!data && count)) { fault = true; return FALSE; }
    if (count) memcpy(store.data + offset, data, count);
    return TRUE;
}
int _plat__NvMemoryClear(unsigned offset, unsigned count)
{
    if (!range(offset, count)) return FALSE;
    memset(store.data + offset, 0xff, count);
    return TRUE;
}
int _plat__NvMemoryMove(unsigned source, unsigned dest, unsigned count)
{
    if (!range(source, count) || !range(dest, count)) return FALSE;
    memmove(store.data + dest, store.data + source, count);
    return TRUE;
}
int _plat__NvGetChangedStatus(unsigned offset, unsigned count, void *data)
{
    if (!range(offset, count) || (!data && count)) { fault = true; return NV_INVALID_LOCATION; }
    return count && memcmp(store.data + offset, data, count) ? NV_HAS_CHANGED : NV_IS_SAME;
}
int _plat__NvCommit(void)
{
    if (!ready() || !tpm_store_commit(&store, false)) { fault = true; return 1; }
    return 0;
}
void _plat__TearDown(void) { fault = true; enabled = false; }
void _plat__SetNvAvail(void) { if (!fault && !store.fault) enabled = !!store.handle; }
void _plat__ClearNvAvail(void) { enabled = false; }
int _plat__NVNeedsManufacture(void) { return store.handle && !store.manufactured; }

bool tpm_engine_reset(void)
{
    if (!store.handle || fault || store.fault) return false;
    if (setjmp(s_jumpBuffer)) { fault = true; return false; }
    enabled = true;
    _plat__Signal_PowerOn();
    _plat__Signal_Reset();
    return ready();
}

void tpm_engine_close(void)
{
    enabled = false;
    tpm_store_close(&store);
}

bool tpm_engine_open(const wchar_t *path, bool create)
{
    if (store.handle) return false;
    fault = false;
    if (!tpm_store_open(&store, path, NV_MEMORY_SIZE, create)) return false;
    enabled = true;
    if (setjmp(s_jumpBuffer)) { fault = true; tpm_engine_close(); return false; }
    if (create && (TPM_Manufacture(MANUF_FIRST_TIME) != MANUF_OK || !ready()
                   || !tpm_store_commit(&store, true))) {
        tpm_engine_close();
        return false;
    }
    if (!tpm_engine_reset()) { tpm_engine_close(); return false; }
    return true;
}

bool tpm_engine_execute(void *context, const uint8_t *command, size_t command_size,
                        uint8_t *response, size_t *response_size)
{
    (void)context;
    if (!ready() || !command || command_size < 10 || command_size > MAX_COMMAND_SIZE
        || !response || !response_size) return false;
    uint8_t request[MAX_COMMAND_SIZE], output[MAX_RESPONSE_SIZE];
    memcpy(request, command, command_size);
    unsigned char *result = output;
    uint32_t size = sizeof(output);
    _plat__RunCommand((uint32_t)command_size, request, &size, &result);
    if (!ready() || !result || size < 10 || size > sizeof(output) || size > *response_size) {
        fault = true;
        return false;
    }
    memcpy(response, result, size);
    *response_size = size;
    return true;
}
