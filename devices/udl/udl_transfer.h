#ifndef CROS_UDL_TRANSFER_H
#define CROS_UDL_TRANSFER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Encode one complete DisplayLink UDL extended-RLE command for a horizontal
 * line. This is the bounded, host-side protocol primitive from the pinned
 * Linux udl_transfer.c source; it does not submit USB traffic. */
bool udl_encode_hline16(const uint8_t *pixels, size_t pixel_count,
                        unsigned log_bpp, uint32_t device_byte_offset,
                        uint8_t *out, size_t out_capacity, size_t *out_size,
                        uint32_t *next_device_byte_offset);

struct udl_vendor_descriptor {
    bool recognized;
    bool max_area_present;
    uint32_t max_area;
};

struct udl_control_request {
    uint8_t request_type;
    uint8_t request;
    uint16_t value;
    uint16_t index;
    uint8_t payload[16];
};

typedef bool (*udl_bulk_submit)(void *,const uint8_t *,size_t);
struct udl_bulk_transport {
    size_t max_transfer;
    size_t max_packet;
    udl_bulk_submit submit;
    void *context;
};

/* Owner-supplied USB bulk path for already encoded UDL commands. The owner
 * chooses endpoint packet geometry; failed callbacks stop at the first failed
 * chunk and never fabricate completion. */
bool udl_bulk_transport_init(struct udl_bulk_transport *,size_t max_transfer,
                             size_t max_packet,udl_bulk_submit,void *context);
bool udl_bulk_transport_submit(struct udl_bulk_transport *,const uint8_t *,size_t);

enum udl_blank_mode {
    UDL_BLANK_MODE_ON = 0x00,
    UDL_BLANK_MODE_BLANKED = 0x01,
    UDL_BLANK_MODE_VSYNC_OFF = 0x03,
    UDL_BLANK_MODE_HSYNC_OFF = 0x05,
    UDL_BLANK_MODE_POWERDOWN = 0x07
};

bool udl_encode_register_write(uint8_t reg, uint8_t value,
                               uint8_t *out, size_t out_capacity,
                               size_t *out_size);
bool udl_encode_blank_mode(enum udl_blank_mode mode,
                           uint8_t *out, size_t out_capacity,
                           size_t *out_size);

struct udl_mode_timing {
    uint16_t hdisplay, htotal, hsync_start, hsync_end;
    uint16_t vdisplay, vtotal, vsync_start, vsync_end;
    uint32_t clock_khz;
};

bool udl_encode_mode_setup(const struct udl_mode_timing *mode,
                           uint8_t *out, size_t out_capacity,
                           size_t *out_size);

/* Build the standard-channel request issued by udl_select_std_channel(). */
bool udl_build_standard_channel_request(struct udl_control_request *out);

/* Parse the vendor descriptor consumed by the pinned Linux UDL driver. */
bool udl_parse_vendor_descriptor(const uint8_t *data, size_t size,
                                 struct udl_vendor_descriptor *out);

#endif
