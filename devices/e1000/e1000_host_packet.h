#ifndef CROS_E1000_HOST_PACKET_H
#define CROS_E1000_HOST_PACKET_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define E1000_HOST_PACKET_MAX 65535u
#define E1000_NPCAP_ERRBUF_SIZE 256u

enum e1000_host_packet_result {
    E1000_HOST_PACKET_OK = 0,
    E1000_HOST_PACKET_WOULD_BLOCK,
    E1000_HOST_PACKET_INVALID,
    E1000_HOST_PACKET_UNSUPPORTED,
    E1000_HOST_PACKET_ADAPTER_NOT_FOUND,
    E1000_HOST_PACKET_BUFFER_TOO_SMALL,
    E1000_HOST_PACKET_TRUNCATED,
    E1000_HOST_PACKET_IO_ERROR
};

enum e1000_host_fcs_state {
    E1000_HOST_FCS_UNKNOWN = 0,
    E1000_HOST_FCS_ABSENT,
    E1000_HOST_FCS_PRESENT
};

/* The host frame is copied exactly as returned by the provider. The Npcap
 * pcap_pkthdr API gives lengths but no Ethernet-FCS provenance, so its RX
 * frames are marked UNKNOWN. Callers must not send them to e1000_receive_fcs(),
 * whose input contract includes the four wire FCS bytes, without new evidence. */
struct e1000_host_frame {
    size_t length;
    enum e1000_host_fcs_state fcs_state;
};

struct e1000_host_packet_ops {
    enum e1000_host_packet_result (*open)(void *context, const char *adapter,
                                          void **handle);
    enum e1000_host_packet_result (*send)(void *context, void *handle,
                                          const uint8_t *frame, size_t length);
    enum e1000_host_packet_result (*receive)(void *context, void *handle,
                                             uint8_t *frame, size_t capacity,
                                             struct e1000_host_frame *result);
    void (*close)(void *context, void *handle);
};

struct e1000_host_packet {
    const struct e1000_host_packet_ops *ops;
    void *context;
    void *handle;
    bool open;
};

void e1000_host_packet_init(struct e1000_host_packet *);
enum e1000_host_packet_result e1000_host_packet_open(
    struct e1000_host_packet *, const struct e1000_host_packet_ops *,
    void *context, const char *adapter);
enum e1000_host_packet_result e1000_host_packet_send(
    struct e1000_host_packet *, const uint8_t *frame, size_t length);
enum e1000_host_packet_result e1000_host_packet_receive(
    struct e1000_host_packet *, uint8_t *frame, size_t capacity,
    struct e1000_host_frame *result);
void e1000_host_packet_close(struct e1000_host_packet *);

/* Small WinPcap-compatible ABI surface used for dynamic Npcap loading. The
 * linked-list prefix and packet header match pcap_if_t/pcap_pkthdr on Windows;
 * no Npcap SDK header or binary is bundled with CrOS-Box. */
struct e1000_npcap_if {
    struct e1000_npcap_if *next;
    const char *name;
    const char *description;
    void *addresses;
    uint32_t flags;
};

struct e1000_npcap_pkthdr {
    int32_t seconds;
    int32_t microseconds;
    uint32_t captured_length;
    uint32_t packet_length;
};

struct e1000_npcap_api {
    int (*find_all_devices)(void *, struct e1000_npcap_if **, char *error_buffer);
    void (*free_all_devices)(void *, struct e1000_npcap_if *);
    void *(*open_live)(void *, const char *name, int snaplen, int promiscuous,
                       int timeout_ms, char *error_buffer);
    int (*set_nonblocking)(void *, void *capture, int enabled,
                           char *error_buffer);
    int (*get_datalink)(void *, void *capture);
    int (*send_packet)(void *, void *capture, const uint8_t *, int length);
    int (*next_packet)(void *, void *capture,
                       const struct e1000_npcap_pkthdr **,
                       const uint8_t **);
    /* Compile and install a filter on capture. The API callback must compile
     * before changing the live capture filter and report failure without
     * claiming the requested filter became active. */
    int (*set_capture_filter)(void *, void *capture, const char *expression,
                              char *error_buffer);
    void (*close_capture)(void *, void *capture);
};

struct e1000_npcap_provider {
    struct e1000_npcap_api api;
    void *api_context;
    void *library;
    void *active_capture;
    unsigned open_handles;
    bool ready;
    char last_error[E1000_NPCAP_ERRBUF_SIZE];
};

void e1000_npcap_provider_init(struct e1000_npcap_provider *);
/* Bind an injected API for host tests or load the installed wpcap.dll at
 * runtime. A null DLL path selects the system's wpcap.dll. */
enum e1000_host_packet_result e1000_npcap_provider_bind(
    struct e1000_npcap_provider *, const struct e1000_npcap_api *,
    void *api_context);
enum e1000_host_packet_result e1000_npcap_provider_load(
    struct e1000_npcap_provider *, const char *dll_path);
enum e1000_host_packet_result e1000_npcap_provider_unload(
    struct e1000_npcap_provider *);
/* Install a BPF expression on an already-open capture handle. */
enum e1000_host_packet_result e1000_npcap_provider_install_filter(
    struct e1000_npcap_provider *, void *capture, const char *expression);
const char *e1000_npcap_provider_error(const struct e1000_npcap_provider *);
const struct e1000_host_packet_ops *e1000_npcap_host_packet_ops(void);

#endif
