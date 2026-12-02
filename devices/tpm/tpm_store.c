#include <windows.h>
#include <bcrypt.h>
#include <stdlib.h>
#include <string.h>
#include "tpm_store.h"

static const uint8_t magic[16] = "CrOSBoxTPMNVv2";
enum { HEADER_SIZE = 64, MAX_NV_SIZE = 16 * 1024 * 1024 };

static void put32(uint8_t *p, uint32_t n)
{ for (unsigned i = 0; i < 4; ++i) p[i] = (uint8_t)(n >> (i * 8)); }
static uint32_t get32(const uint8_t *p)
{ return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

bool tpm_host_random(void *buffer, size_t size)
{
    if (!size) return true;
    if (!buffer || size > ULONG_MAX) return false;
    return BCryptGenRandom(NULL, buffer, (ULONG)size,
                           BCRYPT_USE_SYSTEM_PREFERRED_RNG) >= 0;
}

static bool checksum(const uint8_t *header, const uint8_t *data, uint32_t size,
                     uint8_t out[32])
{
    BCRYPT_ALG_HANDLE alg = NULL;
    BCRYPT_HASH_HANDLE hash = NULL;
    bool ok = BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, NULL, 0) >= 0;
    if (ok) ok = BCryptCreateHash(alg, &hash, NULL, 0, NULL, 0, 0) >= 0;
    if (ok) ok = BCryptHashData(hash, (PUCHAR)header, 32, 0) >= 0;
    if (ok) ok = BCryptHashData(hash, (PUCHAR)data, size, 0) >= 0;
    if (ok) ok = BCryptFinishHash(hash, out, 32, 0) >= 0;
    if (hash) BCryptDestroyHash(hash);
    if (alg) BCryptCloseAlgorithmProvider(alg, 0);
    return ok;
}

static bool transfer(HANDLE h, uint32_t offset, void *buffer, DWORD count, bool write)
{
    LARGE_INTEGER pos = {.QuadPart = offset};
    DWORD done = 0;
    if (!SetFilePointerEx(h, pos, NULL, FILE_BEGIN)) return false;
    BOOL ok = write ? WriteFile(h, buffer, count, &done, NULL)
                    : ReadFile(h, buffer, count, &done, NULL);
    return ok && done == count;
}

void tpm_store_close(struct tpm_store *s)
{
    if (!s) return;
    if (s->handle) CloseHandle(s->handle);
    if (s->data) { SecureZeroMemory(s->data, s->size); free(s->data); }
    s->handle = NULL;
    s->data = NULL;
    s->size = 0;
    s->manufactured = false;
    /* Preserve the fault until a new explicit open attempt. */
}

bool tpm_store_commit(struct tpm_store *s, bool finish_manufacture)
{
    if (!s || !s->handle || !s->data || s->fault) return false;
    uint8_t header[HEADER_SIZE] = {0};
    memcpy(header, magic, sizeof(magic));
    put32(header + 16, s->size);
    put32(header + 20, s->manufactured || finish_manufacture);
    bool ok = checksum(header, s->data, s->size, header + 32)
        && transfer(s->handle, HEADER_SIZE, s->data, s->size, true)
        && FlushFileBuffers(s->handle)
        && transfer(s->handle, 0, header, sizeof(header), true)
        && FlushFileBuffers(s->handle);
    if (!ok) { s->fault = true; return false; }
    s->manufactured = s->manufactured || finish_manufacture;
    return true;
}

bool tpm_store_open(struct tpm_store *s, const wchar_t *path, uint32_t size, bool create)
{
    if (!s || s->handle || s->data) return false;
    memset(s, 0, sizeof(*s));
    if (!path || !size || size > MAX_NV_SIZE) { s->fault = true; return false; }
    HANDLE h = CreateFileW(path, GENERIC_READ | GENERIC_WRITE, 0, NULL,
                          create ? CREATE_NEW : OPEN_EXISTING,
                          FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) { s->fault = true; return false; }
    s->handle = h;
    s->size = size;
    s->data = malloc(size);
    if (!s->data) goto fail;
    if (create) {
        memset(s->data, 0xff, size);
        if (!tpm_store_commit(s, false)) goto fail;
        return true;
    }
    LARGE_INTEGER length;
    uint8_t header[HEADER_SIZE], actual[32];
    if (!GetFileSizeEx(h, &length) || length.QuadPart != HEADER_SIZE + (int64_t)size
        || !transfer(h, 0, header, sizeof(header), false)
        || memcmp(header, magic, sizeof(magic)) || get32(header + 16) != size
        || get32(header + 20) != 1 || get32(header + 24) || get32(header + 28)
        || !transfer(h, HEADER_SIZE, s->data, size, false)
        || !checksum(header, s->data, size, actual)
        || memcmp(actual, header + 32, sizeof(actual))) goto fail;
    s->manufactured = true;
    return true;
fail:
    s->fault = true;
    tpm_store_close(s);
    return false;
}
