#include "amd_vfct.h"
#include <string.h>

#define VFCT_HEADER_SIZE 0x48U
#define VFCT_IMAGE_HEADER_SIZE 0x1cU
#define VFCT_IMAGE_OFFSET_FIELD 0x34U
#define VFCT_VENDOR_ID_FIELD 0x0cU
#define VFCT_DEVICE_ID_FIELD 0x0eU

static uint16_t le16(const uint8_t *p)
{ return (uint16_t)p[0] | ((uint16_t)p[1] << 8); }
static uint32_t le32(const uint8_t *p)
{ return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
         ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }

bool amd_vfct_find_image(const uint8_t *table, size_t size,
                         uint32_t bus, uint32_t device, uint32_t function,
                         uint16_t vendor_id, uint16_t device_id,
                         struct amd_vfct_image *out)
{
    uint32_t length, offset;
    if (!table || !out || size < VFCT_HEADER_SIZE ||
        memcmp(table, "VFCT", 4) != 0)
        return false;
    length = le32(table + 4);
    if (length < VFCT_HEADER_SIZE || length > size)
        return false;
    offset = le32(table + VFCT_IMAGE_OFFSET_FIELD);
    if (offset < VFCT_HEADER_SIZE || offset > length)
        return false;
    while (offset < length) {
        uint32_t image_length;
        if (length - offset < VFCT_IMAGE_HEADER_SIZE)
            return false;
        image_length = le32(table + offset + 24);
        /* A zero-sized image would never advance the cursor.  Linux's
         * amdgpu_acpi_vfct_bios path treats it as malformed rather than
         * accepting an empty VBIOS. */
        if (!image_length || image_length > length - offset - VFCT_IMAGE_HEADER_SIZE)
            return false;
        if (le32(table + offset) == bus &&
            le32(table + offset + 4) == device &&
            le32(table + offset + 8) == function &&
            le16(table + offset + VFCT_VENDOR_ID_FIELD) == vendor_id &&
            le16(table + offset + VFCT_DEVICE_ID_FIELD) == device_id) {
            const uint8_t *image = table + offset + VFCT_IMAGE_HEADER_SIZE;
            if (image_length < 2 || image[0] != 0x55 || image[1] != 0xaa)
                return false;
            out->offset = (size_t)offset + VFCT_IMAGE_HEADER_SIZE;
            out->length = image_length;
            out->bus = bus; out->device = device; out->function = function;
            out->vendor_id = vendor_id; out->device_id = device_id;
            return true;
        }
        offset += VFCT_IMAGE_HEADER_SIZE + image_length;
    }
    return false;
}
