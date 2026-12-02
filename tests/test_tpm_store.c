#include <windows.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "tpm_store.h"

int main(void)
{
    wchar_t dir[MAX_PATH], path[MAX_PATH];
    assert(GetTempPathW(MAX_PATH, dir));
    assert(GetTempFileNameW(dir, L"cts", 0, path));
    /* Reserved empty file must never be overwritten by create. */
    struct tpm_store s = {0}, other = {0};
    assert(!tpm_store_open(&s, path, 256, true));
    assert(DeleteFileW(path));
    assert(!tpm_store_open(&s, path, 256, false));
    assert(tpm_store_open(&s, path, 256, true));
    assert(!s.manufactured);
    assert(!tpm_store_open(&other, path, 256, false));
    for (unsigned i = 0; i < s.size; ++i) assert(s.data[i] == 0xff);
    s.data[100] = 0x42;
    assert(tpm_store_commit(&s, false));
    tpm_store_close(&s);
    /* Interrupted first manufacture cannot become an initialized TPM. */
    assert(!tpm_store_open(&s, path, 256, false));
    assert(DeleteFileW(path));
    assert(tpm_store_open(&s, path, 256, true));
    s.data[100] = 0x42;
    assert(tpm_store_commit(&s, true));
    tpm_store_close(&s);
    assert(!tpm_store_open(&s, path, 255, false));
    assert(tpm_store_open(&s, path, 256, false));
    assert(s.manufactured && s.data[100] == 0x42);
    s.data[200] = 0x77;
    assert(tpm_store_commit(&s, false));
    tpm_store_close(&s);
    assert(tpm_store_open(&s, path, 256, false));
    assert(s.manufactured && s.data[200] == 0x77);
    /* A real invalid-handle write failure must latch, never report success. */
    assert(CloseHandle(s.handle));
    s.handle = INVALID_HANDLE_VALUE;
    s.data[200] = 0x88;
    assert(!tpm_store_commit(&s, false) && s.fault);
    assert(!tpm_store_commit(&s, false));
    s.handle = NULL;
    tpm_store_close(&s);
    assert(tpm_store_open(&s, path, 256, false));
    assert(s.data[200] == 0x77);
    tpm_store_close(&s);
    HANDLE h = CreateFileW(path, GENERIC_READ | GENERIC_WRITE, 0, NULL,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    assert(h != INVALID_HANDLE_VALUE);
    assert(SetFilePointer(h, 64 + 100, NULL, FILE_BEGIN) != INVALID_SET_FILE_POINTER);
    DWORD written;
    unsigned char corrupt = 0x43;
    assert(WriteFile(h, &corrupt, 1, &written, NULL) && written == 1);
    CloseHandle(h);
    assert(!tpm_store_open(&s, path, 256, false));
    assert(!tpm_store_open(&s, path, 256, true));
    assert(DeleteFileW(path));
    unsigned char a[64], b[64];
    assert(tpm_host_random(a, sizeof(a)) && tpm_host_random(b, sizeof(b)));
    assert(memcmp(a, b, sizeof(a)) != 0); /* Sanity check, not an entropy proof. */
    assert(tpm_host_random(NULL, 0));
    assert(!tpm_host_random(NULL, 1));
    puts("TPM Windows storage/entropy tests passed");
    return 0;
}
