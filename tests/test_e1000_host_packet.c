#include "e1000_host_packet.h"
#include "e1000_host_link.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

struct fake_api {
    struct e1000_npcap_if second, first;
    bool no_target, loopback, fail_find, fail_open, fail_nonblocking, fail_send;
    bool fail_filter;
    int datalink, next_status;
    unsigned free_calls, open_calls, nonblocking_calls, datalink_calls;
    unsigned send_calls, next_calls, close_calls;
    int snaplen, promiscuous, timeout_ms, nonblocking;
    void *capture;
    uint8_t sent[E1000_HOST_PACKET_MAX];
    size_t sent_length;
    struct e1000_npcap_pkthdr header;
    uint8_t received[64];
    char installed_filter[512];
    unsigned filter_calls;
    char error[E1000_NPCAP_ERRBUF_SIZE];
};

static int fake_find(void *context, struct e1000_npcap_if **devices,
                     char *error) {
    struct fake_api *f = context;
    if (f->fail_find) { strcpy(error, "injected enumeration failure"); return -1; }
    f->first = (struct e1000_npcap_if){f->no_target ? NULL : &f->second,
                                       "\\Device\\NPF_{TARGET}", "target",
                                       NULL, f->loopback ? 1u : 0u};
    f->second = (struct e1000_npcap_if){NULL, "\\Device\\NPF_{OTHER}",
                                        "other", NULL, 0};
    if (f->no_target) {
        f->first.name = "\\Device\\NPF_{OTHER}";
        *devices = &f->first;
    } else {
        *devices = &f->first;
    }
    return 0;
}

static void fake_free(void *context, struct e1000_npcap_if *devices) {
    struct fake_api *f = context;
    assert(devices == &f->first);
    f->free_calls++;
}

static void *fake_open_live(void *context, const char *name, int snaplen,
                            int promiscuous, int timeout_ms, char *error) {
    struct fake_api *f = context;
    f->open_calls++; f->snaplen = snaplen; f->promiscuous = promiscuous;
    f->timeout_ms = timeout_ms;
    if (strcmp(name, "\\Device\\NPF_{TARGET}") != 0) return NULL;
    if (f->fail_open) { strcpy(error, "injected open failure"); return NULL; }
    return f->capture;
}

static int fake_nonblocking(void *context, void *capture, int enabled,
                            char *error) {
    struct fake_api *f = context;
    assert(capture == f->capture);
    f->nonblocking_calls++; f->nonblocking = enabled;
    if (f->fail_nonblocking) { strcpy(error, "injected nonblocking failure"); return -1; }
    return 0;
}

static int fake_datalink(void *context, void *capture) {
    struct fake_api *f = context;
    assert(capture == f->capture);
    f->datalink_calls++;
    return f->datalink;
}

static int fake_send(void *context, void *capture, const uint8_t *frame,
                     int length) {
    struct fake_api *f = context;
    assert(capture == f->capture);
    f->send_calls++;
    if (f->fail_send) return -1;
    assert(length > 0 && (size_t)length <= sizeof f->sent);
    memcpy(f->sent, frame, (size_t)length); f->sent_length = (size_t)length;
    return 0;
}

static int fake_next(void *context, void *capture,
                     const struct e1000_npcap_pkthdr **header,
                     const uint8_t **frame) {
    struct fake_api *f = context;
    assert(capture == f->capture);
    f->next_calls++;
    if (f->next_status == 1) { *header = &f->header; *frame = f->received; }
    return f->next_status;
}

static int fake_set_capture_filter(void *context, void *capture,
                                   const char *expression, char *error) {
    struct fake_api *f = context;
    assert(capture == f->capture);
    f->filter_calls++;
    if (f->fail_filter) {
        strcpy(error, "injected BPF install failure");
        return -1; /* Preserve the previously active filter. */
    }
    size_t length = strlen(expression);
    assert(length < sizeof f->installed_filter);
    memcpy(f->installed_filter, expression, length + 1);
    return 0;
}

static void fake_close(void *context, void *capture) {
    struct fake_api *f = context;
    assert(capture == f->capture);
    f->close_calls++;
}

static struct e1000_npcap_api fake_api_table(void) {
    return (struct e1000_npcap_api){fake_find, fake_free, fake_open_live,
        fake_nonblocking, fake_datalink, fake_send, fake_next,
        fake_set_capture_filter, fake_close};
}

static void setup(struct fake_api *fake, struct e1000_npcap_provider *provider,
                  struct e1000_host_packet *packet) {
    memset(fake, 0, sizeof *fake);
    fake->capture = fake;
    fake->datalink = 1; /* DLT_EN10MB */
    fake->next_status = 0;
    e1000_npcap_provider_init(provider);
    e1000_host_packet_init(packet);
    struct e1000_npcap_api api = fake_api_table();
    assert(e1000_npcap_provider_bind(provider, &api, fake) == E1000_HOST_PACKET_OK);
}

static void test_selection_and_open_lifecycle(void) {
    struct fake_api f; struct e1000_npcap_provider provider;
    struct e1000_host_packet packet; setup(&f, &provider, &packet);
    assert(e1000_host_packet_open(&packet, e1000_npcap_host_packet_ops(),
        &provider, "\\Device\\NPF_{MISSING}") == E1000_HOST_PACKET_ADAPTER_NOT_FOUND);
    assert(f.open_calls == 0 && f.free_calls == 1 && !packet.open);
    f.no_target = true;
    assert(e1000_host_packet_open(&packet, e1000_npcap_host_packet_ops(),
        &provider, "\\Device\\NPF_{TARGET}") == E1000_HOST_PACKET_ADAPTER_NOT_FOUND);
    assert(f.open_calls == 0 && f.free_calls == 2);
    f.no_target = false;
    assert(e1000_host_packet_open(&packet, e1000_npcap_host_packet_ops(),
        &provider, "") == E1000_HOST_PACKET_INVALID);
    assert(e1000_host_packet_open(&packet, e1000_npcap_host_packet_ops(),
        &provider, "\\Device\\NPF_{TARGET}") == E1000_HOST_PACKET_OK);
    assert(packet.open && packet.handle == f.capture && provider.open_handles == 1);
    assert(f.snaplen == E1000_HOST_PACKET_MAX && f.promiscuous == 1 &&
           f.timeout_ms == 1 && f.nonblocking == 1);
    assert(f.nonblocking_calls == 1 && f.datalink_calls == 1);
    assert(e1000_npcap_provider_unload(&provider) == E1000_HOST_PACKET_INVALID);
    e1000_host_packet_close(&packet); e1000_host_packet_close(&packet);
    assert(!packet.open && f.close_calls == 1 && provider.open_handles == 0);
    assert(e1000_npcap_provider_unload(&provider) == E1000_HOST_PACKET_OK);
}

static void test_send_receive_and_bounds(void) {
    struct fake_api f; struct e1000_npcap_provider provider;
    struct e1000_host_packet packet; setup(&f, &provider, &packet);
    assert(e1000_host_packet_open(&packet, e1000_npcap_host_packet_ops(),
        &provider, "\\Device\\NPF_{TARGET}") == E1000_HOST_PACKET_OK);
    uint8_t source[64], destination[64];
    for (size_t i = 0; i < sizeof source; ++i) source[i] = (uint8_t)(i * 17u);
    assert(e1000_host_packet_send(&packet, source, sizeof source) == E1000_HOST_PACKET_OK);
    assert(f.send_calls == 1 && f.sent_length == sizeof source &&
           memcmp(f.sent, source, sizeof source) == 0);
    assert(e1000_host_packet_send(&packet, source, 0) == E1000_HOST_PACKET_INVALID);
    assert(e1000_host_packet_send(&packet, source, E1000_HOST_PACKET_MAX + 1u) ==
           E1000_HOST_PACKET_INVALID);
    f.fail_send = true;
    assert(e1000_host_packet_send(&packet, source, sizeof source) == E1000_HOST_PACKET_IO_ERROR);
    assert(f.send_calls == 2);

    memset(destination, 0xA5, sizeof destination);
    struct e1000_host_frame result = {99, E1000_HOST_FCS_PRESENT};
    assert(e1000_host_packet_receive(&packet, destination, sizeof destination,
        &result) == E1000_HOST_PACKET_WOULD_BLOCK);
    assert(result.length == 99 && result.fcs_state == E1000_HOST_FCS_PRESENT);

    f.next_status = 1;
    for (size_t i = 0; i < sizeof f.received; ++i) f.received[i] = (uint8_t)(255u - i);
    f.header = (struct e1000_npcap_pkthdr){0, 0, sizeof f.received, sizeof f.received};
    assert(e1000_host_packet_receive(&packet, destination, sizeof destination,
        &result) == E1000_HOST_PACKET_OK);
    assert(result.length == sizeof f.received && result.fcs_state == E1000_HOST_FCS_UNKNOWN);
    assert(memcmp(destination, f.received, sizeof f.received) == 0);

    memset(destination, 0xA5, sizeof destination);
    result = (struct e1000_host_frame){77, E1000_HOST_FCS_ABSENT};
    assert(e1000_host_packet_receive(&packet, destination, sizeof destination - 1,
        &result) == E1000_HOST_PACKET_BUFFER_TOO_SMALL);
    assert(result.length == 77 && result.fcs_state == E1000_HOST_FCS_ABSENT &&
           destination[0] == 0xA5);
    f.header.packet_length++;
    assert(e1000_host_packet_receive(&packet, destination, sizeof destination,
        &result) == E1000_HOST_PACKET_TRUNCATED);
    assert(result.length == 77 && destination[0] == 0xA5);
    f.next_status = -1;
    assert(e1000_host_packet_receive(&packet, destination, sizeof destination,
        &result) == E1000_HOST_PACKET_IO_ERROR);
    e1000_host_packet_close(&packet);
    assert(e1000_npcap_provider_unload(&provider) == E1000_HOST_PACKET_OK);
}

static void test_capture_filter_installation_and_failure(void) {
    struct fake_api f; struct e1000_npcap_provider provider;
    struct e1000_host_packet packet; setup(&f, &provider, &packet);
    assert(e1000_npcap_provider_install_filter(&provider, f.capture,
        "ether dst 02:00:00:00:00:01") == E1000_HOST_PACKET_INVALID);
    assert(e1000_host_packet_open(&packet, e1000_npcap_host_packet_ops(),
        &provider, "\\Device\\NPF_{TARGET}") == E1000_HOST_PACKET_OK);
    assert(e1000_npcap_provider_install_filter(&provider, &provider,
        "ether dst 02:00:00:00:00:01") == E1000_HOST_PACKET_INVALID);
    assert(f.filter_calls == 0);
    assert(e1000_npcap_provider_install_filter(&provider, packet.handle,
        "ether dst 02:00:00:00:00:01 or ether dst ff:ff:ff:ff:ff:ff") ==
        E1000_HOST_PACKET_OK);
    assert(f.filter_calls == 1);
    assert(strcmp(f.installed_filter,
        "ether dst 02:00:00:00:00:01 or ether dst ff:ff:ff:ff:ff:ff") == 0);

    f.fail_filter = true;
    assert(e1000_npcap_provider_install_filter(&provider, packet.handle,
        "ether dst 01:00:5e:00:00:01") == E1000_HOST_PACKET_IO_ERROR);
    assert(strcmp(f.installed_filter,
        "ether dst 02:00:00:00:00:01 or ether dst ff:ff:ff:ff:ff:ff") == 0);
    assert(strstr(e1000_npcap_provider_error(&provider),
        "injected BPF install failure") != NULL);
    assert(f.filter_calls == 2);
    assert(e1000_npcap_provider_install_filter(&provider, packet.handle, "") ==
        E1000_HOST_PACKET_INVALID);
    e1000_host_packet_close(&packet);
    assert(e1000_npcap_provider_install_filter(&provider, packet.handle,
        "ether dst 02:00:00:00:00:01") == E1000_HOST_PACKET_INVALID);
    assert(e1000_npcap_provider_unload(&provider) == E1000_HOST_PACKET_OK);
}

static void test_open_failures_and_linktype(void) {
    struct fake_api f; struct e1000_npcap_provider provider;
    struct e1000_host_packet packet; setup(&f, &provider, &packet);
    f.fail_nonblocking = true;
    assert(e1000_host_packet_open(&packet, e1000_npcap_host_packet_ops(),
        &provider, "\\Device\\NPF_{TARGET}") == E1000_HOST_PACKET_IO_ERROR);
    assert(f.close_calls == 1 && provider.open_handles == 0 && !packet.open);
    f.fail_nonblocking = false; f.datalink = 127; /* Radiotap, not Ethernet. */
    assert(e1000_host_packet_open(&packet, e1000_npcap_host_packet_ops(),
        &provider, "\\Device\\NPF_{TARGET}") == E1000_HOST_PACKET_UNSUPPORTED);
    assert(f.close_calls == 2 && provider.open_handles == 0 && !packet.open);
    f.datalink = 1; f.fail_find = true;
    assert(e1000_host_packet_open(&packet, e1000_npcap_host_packet_ops(),
        &provider, "\\Device\\NPF_{TARGET}") == E1000_HOST_PACKET_IO_ERROR);
    assert(f.open_calls == 2);
    f.fail_find = false; f.fail_open = true;
    assert(e1000_host_packet_open(&packet, e1000_npcap_host_packet_ops(),
        &provider, "\\Device\\NPF_{TARGET}") == E1000_HOST_PACKET_IO_ERROR);
    assert(f.close_calls == 2 && provider.open_handles == 0);
    assert(e1000_npcap_provider_unload(&provider) == E1000_HOST_PACKET_OK);
}

static void test_loopback_is_not_external(void) {
    struct fake_api f; struct e1000_npcap_provider provider;
    struct e1000_host_packet packet; setup(&f, &provider, &packet);
    f.loopback = true; /* PCAP_IF_LOOPBACK */
    assert(e1000_host_packet_open(&packet, e1000_npcap_host_packet_ops(),
        &provider, "\\Device\\NPF_{TARGET}") == E1000_HOST_PACKET_UNSUPPORTED);
    assert(f.open_calls == 0 && f.free_calls == 1 && !packet.open);
    assert(strstr(e1000_npcap_provider_error(&provider), "loopback") != NULL);
    assert(e1000_npcap_provider_unload(&provider) == E1000_HOST_PACKET_OK);
}

static void test_host_link_boundary(void) {
    struct fake_api f; struct e1000_npcap_provider provider;
    struct e1000_host_packet packet; setup(&f, &provider, &packet);
    assert(e1000_host_packet_open(&packet, e1000_npcap_host_packet_ops(),
        &provider, "\\Device\\NPF_{TARGET}") == E1000_HOST_PACKET_OK);
    struct e1000_host_link link; e1000_host_link_init(&link, &packet);
    assert(e1000_host_link_poll_rx(&link) == E1000_HOST_LINK_RX_IDLE);
    assert(f.next_calls == 1);

    uint8_t tx[60]; for (size_t i=0;i<sizeof tx;i++)tx[i]=(uint8_t)(i+1);
    assert(e1000_host_link_tx_sink(&link,tx,sizeof tx));
    assert(f.send_calls == 1 && f.sent_length == sizeof tx &&
           !memcmp(f.sent,tx,sizeof tx));
    f.fail_send=true;
    assert(!e1000_host_link_tx_sink(&link,tx,sizeof tx));
    assert(link.tx_result == E1000_HOST_PACKET_IO_ERROR && f.send_calls == 2);
    f.fail_send=false;

    f.next_status=1;
    memset(f.received,0x5a,sizeof f.received);
    f.header=(struct e1000_npcap_pkthdr){0,0,sizeof f.received,sizeof f.received};
    assert(e1000_host_link_poll_rx(&link) ==
           E1000_HOST_LINK_RX_UNSUPPORTED_MAC_CONTRACT);
    assert(link.rx_provider_result == E1000_HOST_PACKET_OK &&
           link.rx_frame.length == sizeof f.received &&
           link.rx_frame.fcs_state == E1000_HOST_FCS_UNKNOWN &&
           !memcmp(link.rx_bytes,f.received,sizeof f.received));
    /* This boundary exposes no receive-completion callback or guest-memory
     * handle: the received packet cannot publish RX DMA/DD/IRQ state. */
    e1000_host_packet_close(&packet);
    assert(e1000_npcap_provider_unload(&provider) == E1000_HOST_PACKET_OK);
}

static void test_missing_dll_and_bad_api(void) {
    struct e1000_npcap_provider provider; e1000_npcap_provider_init(&provider);
#ifdef _WIN32
    assert(e1000_npcap_provider_load(&provider,
        "C:\\CrOS-Box-no-such-pcap\\wpcap.dll") == E1000_HOST_PACKET_UNSUPPORTED);
#else
    assert(e1000_npcap_provider_load(&provider, "wpcap.dll") == E1000_HOST_PACKET_UNSUPPORTED);
#endif
    assert(!provider.ready && !provider.library &&
           e1000_npcap_provider_error(&provider)[0] != 0);
    struct e1000_npcap_api api = fake_api_table(); api.get_datalink = NULL;
    assert(e1000_npcap_provider_bind(&provider, &api, NULL) == E1000_HOST_PACKET_INVALID);
}

int main(void) {
    test_selection_and_open_lifecycle();
    test_send_receive_and_bounds();
    test_capture_filter_installation_and_failure();
    test_open_failures_and_linktype();
    test_loopback_is_not_external();
    test_host_link_boundary();
    test_missing_dll_and_bad_api();
    puts("e1000 host packet provider: exact adapter, nonblocking Ethernet, raw frames, FCS provenance and failures passed");
    return 0;
}
