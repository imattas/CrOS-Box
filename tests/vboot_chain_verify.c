/* Diagnostic native signature-chain harness. No boot, rollback, or TPM policy.
 * The root key is an explicit input, NOT a host-protected trust anchor.
 * Upstream verification routines modify signatures in memory, never input files. */
#include "2common.h"
#include "2rsa.h"
#include <stdarg.h>

void vb2ex_printf(const char *func, const char *fmt, ...)
{
    va_list args;
    if (func) fprintf(stderr, "%s: ", func);
    va_start(args, fmt); vfprintf(stderr, fmt, args); va_end(args);
}
void vb2ex_abort(void) { abort(); }

struct blob { uint8_t *data; uint32_t size; };
static bool load(const char *path, struct blob *b)
{
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    bool ok = false;
    if (fseek(f, 0, SEEK_END)) goto out;
    long size = ftell(f);
    if (size <= 0 || size > 64 * 1024 * 1024 || fseek(f, 0, SEEK_SET)) goto out;
    b->data = malloc((size_t)size);
    if (!b->data) goto out;
    b->size = (uint32_t)size;
    ok = fread(b->data, 1, b->size, f) == b->size;
out:
    fclose(f);
    return ok;
}
static bool checked(const char *stage, vb2_error_t result)
{
    if (result) fprintf(stderr, "%s rejected: 0x%x\n", stage, result);
    return result == VB2_SUCCESS;
}

static bool verify(struct blob root, struct blob fw, struct blob body, struct blob kernel)
{
    uint8_t scratch[65536] __attribute__((aligned(VB2_WORKBUF_ALIGN)));
    struct vb2_workbuf wb;
    struct vb2_public_key root_key, fw_key, kernel_key, data_key;
    vb2_workbuf_init(&wb, scratch, sizeof(scratch));
    /* Upstream unpack reads key_offset/key_size before its containment check. */
    if (root.size < sizeof(struct vb2_packed_key)) return false;
    if (!checked("root key", vb2_unpack_key_buffer(&root_key, root.data, root.size))) return false;
    if (fw.size < sizeof(struct vb2_keyblock)) return false;
    struct vb2_keyblock *fblock = (void *)fw.data;
    if (!checked("firmware keyblock", vb2_verify_keyblock(fblock, fw.size, &root_key, &wb))) return false;
    if (!checked("firmware data key", vb2_unpack_key(&fw_key, &fblock->data_key))) return false;
    uint32_t offset = fblock->keyblock_size;
    if (offset > fw.size || fw.size - offset < sizeof(struct vb2_fw_preamble)) return false;
    struct vb2_fw_preamble *fp = (void *)(fw.data + offset);
    if (!checked("firmware preamble", vb2_verify_fw_preamble(fp, fw.size - offset, &fw_key, &wb))) return false;
    if (!checked("firmware body", vb2_verify_data(body.data, body.size, &fp->body_signature, &fw_key, &wb))) return false;
    if (!checked("kernel signing key", vb2_unpack_key(&kernel_key, &fp->kernel_subkey))) return false;
    if (kernel.size < sizeof(struct vb2_keyblock)) return false;
    struct vb2_keyblock *kblock = (void *)kernel.data;
    if (!checked("kernel keyblock", vb2_verify_keyblock(kblock, kernel.size, &kernel_key, &wb))) return false;
    if (!checked("kernel data key", vb2_unpack_key(&data_key, &kblock->data_key))) return false;
    offset = kblock->keyblock_size;
    if (offset > kernel.size || kernel.size - offset < sizeof(struct vb2_kernel_preamble)) return false;
    struct vb2_kernel_preamble *kp = (void *)(kernel.data + offset);
    if (!checked("kernel preamble", vb2_verify_kernel_preamble(kp, kernel.size - offset, &data_key, &wb))) return false;
    if (kp->preamble_size > kernel.size - offset) return false;
    offset += kp->preamble_size;
    return checked("kernel body", vb2_verify_data(kernel.data + offset, kernel.size - offset,
                                                  &kp->body_signature, &data_key, &wb));
}

static bool verify_recovery_kernel(struct blob recovery_key_blob, struct blob kernel)
{
    uint8_t scratch[65536] __attribute__((aligned(VB2_WORKBUF_ALIGN)));
    struct vb2_workbuf wb;
    struct vb2_public_key recovery_key, data_key;
    vb2_workbuf_init(&wb, scratch, sizeof(scratch));
    if (recovery_key_blob.size < sizeof(struct vb2_packed_key) ||
        kernel.size < sizeof(struct vb2_keyblock)) return false;
    if (!checked("recovery key", vb2_unpack_key_buffer(&recovery_key,
                                                        recovery_key_blob.data,
                                                        recovery_key_blob.size))) return false;
    struct vb2_keyblock *kblock = (void *)kernel.data;
    if (!checked("recovery kernel keyblock",
                 vb2_verify_keyblock(kblock, kernel.size, &recovery_key, &wb))) return false;
    if (!checked("recovery kernel data key", vb2_unpack_key(&data_key, &kblock->data_key))) return false;
    uint32_t offset = kblock->keyblock_size;
    if (offset > kernel.size || kernel.size - offset < sizeof(struct vb2_kernel_preamble)) return false;
    struct vb2_kernel_preamble *kp = (void *)(kernel.data + offset);
    if (!checked("recovery kernel preamble",
                 vb2_verify_kernel_preamble(kp, kernel.size - offset, &data_key, &wb))) return false;
    if (kp->preamble_size > kernel.size - offset) return false;
    offset += kp->preamble_size;
    return checked("recovery kernel body",
                   vb2_verify_data(kernel.data + offset, kernel.size - offset,
                                   &kp->body_signature, &data_key, &wb));
}

int main(int argc, char **argv)
{
    if (argc == 4 && !strcmp(argv[1], "--recovery")) {
        struct blob inputs[2] = {{0}};
        /* Keep input/setup errors distinct from a signature rejection. The
         * host selector may mark a trial slot BAD only for a real rejection. */
        int result = 2;
        if (!load(argv[2], &inputs[0]) || !load(argv[3], &inputs[1])) {
            fprintf(stderr, "Cannot read bounded recovery-key/kernel inputs\n");
            goto recovery_cleanup;
        }
        result = 1;
        if (verify_recovery_kernel(inputs[0], inputs[1])) {
            puts("Recovery kernel signature verified against supplied recovery key.");
            result = 0;
        }
recovery_cleanup:
        for (int i = 0; i < 2; i++) free(inputs[i].data);
        return result;
    }
    if (argc != 5) {
        fprintf(stderr, "Usage: %s ROOT_KEY VBLOCK FW_BODY KERNEL_PARTITION\n"
                        "       %s --recovery GBB_RECOVERY_KEY KERNEL_PARTITION\n", argv[0], argv[0]);
        return 2;
    }
    struct blob inputs[4] = {{0}};
    /* A missing/unreadable/oversized verifier input is an operational error,
     * not evidence that the selected kernel's signature is invalid. */
    int result = 2;
    for (int i = 0; i < 4; i++) {
        if (!load(argv[i + 1], &inputs[i])) {
            fprintf(stderr, "Cannot read bounded input %d\n", i + 1);
            goto cleanup;
        }
    }
    result = 1;
    if (verify(inputs[0], inputs[1], inputs[2], inputs[3])) {
        puts("Firmware and kernel signature chain verified against supplied root key.");
        result = 0;
    }
cleanup:
    for (int i = 0; i < 4; i++) free(inputs[i].data);
    return result;
}
