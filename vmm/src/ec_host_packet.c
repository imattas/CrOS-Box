#include "ec_host_packet.h"
#include <string.h>

static uint16_t read16(const uint8_t *p) {
    return (uint16_t)(p[0] | (uint16_t)p[1] << 8);
}
static void write16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}
static bool packet(const uint8_t *request, size_t request_size,
                    uint8_t *response, size_t capacity, size_t *written,
                    ec_packet_dispatch dispatch, void *context,bool preserve) {
    if (!request || !response || !written || !dispatch ||
        capacity < 8 || capacity > EC_PACKET_MAX)
        return false;
    uint8_t input[EC_PACKET_MAX], output[EC_PACKET_MAX] = {0};
    struct ec_packet_reply reply = {0};
    if(preserve)memcpy(reply.data,response+8,capacity-8);
    if (request_size < 8 || request_size > EC_PACKET_MAX) {
        reply.result = 13; /* EC_RES_REQUEST_TRUNCATED */
    } else {
        memcpy(input, request, request_size);
        size_t size = read16(input + 6);
        if (input[0] != 3) {
            reply.result = 12; /* EC_RES_INVALID_HEADER */
        } else if (size > request_size - 8) {
            reply.result = 13;
        } else {
            uint8_t sum = 0;
            for (size_t i = 0; i < 8 + size; i++)
                sum += input[i];
            if (sum) {
                reply.result = 7; /* EC_RES_INVALID_CHECKSUM */
            } else if (!dispatch(context, read16(input + 2), input[4],
                                 input + 8, size, &reply)) {
                return false; /* Never synthesize a result for missing behavior. */
            }
        }
    }
    if (reply.result) {
        reply.size = 0;
    } else if (reply.size > capacity - 8) {
        reply.result = 14; /* EC_RES_RESPONSE_TOO_BIG */
        reply.size = 0;
    }
    output[0] = 3;
    write16(output + 2, reply.result);
    write16(output + 4, (uint16_t)reply.size);
    memcpy(output + 8, reply.data, reply.size);
    uint8_t sum = 0;
    for (size_t i = 0; i < 8 + reply.size; i++)
        sum += output[i];
    output[1] = (uint8_t)-sum;
    memcpy(response, output, 8 + reply.size);
    *written = 8 + reply.size;
    return true;
}
bool ec_host_packet(const uint8_t *request,size_t size,uint8_t *response,
                    size_t capacity,size_t *written,ec_packet_dispatch dispatch,void *context) {
    return packet(request,size,response,capacity,written,dispatch,context,false);
}
bool ec_host_packet_preserve(const uint8_t *request,size_t size,uint8_t *response,
                             size_t capacity,size_t *written,ec_packet_dispatch dispatch,void *context) {
    return packet(request,size,response,capacity,written,dispatch,context,true);
}
