#include "e1000_host_packet.h"

#include <limits.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

static bool valid_ops(const struct e1000_host_packet_ops *ops) {
    return ops && ops->open && ops->send && ops->receive && ops->close;
}

void e1000_host_packet_init(struct e1000_host_packet *packet) {
    if (packet) *packet = (struct e1000_host_packet){0};
}

enum e1000_host_packet_result e1000_host_packet_open(
    struct e1000_host_packet *packet, const struct e1000_host_packet_ops *ops,
    void *context, const char *adapter) {
    if (!packet || !valid_ops(ops) || !adapter || !adapter[0] ||
        strlen(adapter) >= E1000_NPCAP_ERRBUF_SIZE || packet->open)
        return E1000_HOST_PACKET_INVALID;
    void *handle = NULL;
    enum e1000_host_packet_result result = ops->open(context, adapter, &handle);
    if (result != E1000_HOST_PACKET_OK) return result;
    if (!handle) return E1000_HOST_PACKET_IO_ERROR;
    *packet = (struct e1000_host_packet){ops, context, handle, true};
    return E1000_HOST_PACKET_OK;
}

enum e1000_host_packet_result e1000_host_packet_send(
    struct e1000_host_packet *packet, const uint8_t *frame, size_t length) {
    if (!packet || !packet->open || !frame || !length ||
        length > E1000_HOST_PACKET_MAX)
        return E1000_HOST_PACKET_INVALID;
    return packet->ops->send(packet->context, packet->handle, frame, length);
}

enum e1000_host_packet_result e1000_host_packet_receive(
    struct e1000_host_packet *packet, uint8_t *frame, size_t capacity,
    struct e1000_host_frame *result) {
    if (!packet || !packet->open || !frame || !capacity ||
        capacity > E1000_HOST_PACKET_MAX || !result)
        return E1000_HOST_PACKET_INVALID;
    struct e1000_host_frame received = {0};
    enum e1000_host_packet_result status = packet->ops->receive(
        packet->context, packet->handle, frame, capacity, &received);
    if (status != E1000_HOST_PACKET_OK) return status;
    if (!received.length || received.length > capacity ||
        received.length > E1000_HOST_PACKET_MAX)
        return E1000_HOST_PACKET_IO_ERROR;
    *result = received;
    return E1000_HOST_PACKET_OK;
}

void e1000_host_packet_close(struct e1000_host_packet *packet) {
    if (!packet) return;
    if (packet->open && packet->ops && packet->ops->close)
        packet->ops->close(packet->context, packet->handle);
    *packet = (struct e1000_host_packet){0};
}

static void set_error(struct e1000_npcap_provider *provider, const char *text) {
    if (!provider) return;
    if (!text) text = "";
    size_t length = strlen(text);
    if (length >= sizeof provider->last_error)
        length = sizeof provider->last_error - 1;
    memcpy(provider->last_error, text, length);
    provider->last_error[length] = 0;
}

void e1000_npcap_provider_init(struct e1000_npcap_provider *provider) {
    if (provider) *provider = (struct e1000_npcap_provider){0};
}

enum e1000_host_packet_result e1000_npcap_provider_bind(
    struct e1000_npcap_provider *provider, const struct e1000_npcap_api *api,
    void *context) {
    if (!provider || !api || !api->find_all_devices || !api->free_all_devices ||
        !api->open_live || !api->set_nonblocking || !api->send_packet ||
        !api->get_datalink || !api->next_packet ||
        !api->set_capture_filter || !api->close_capture ||
        provider->open_handles ||
        provider->library)
        return E1000_HOST_PACKET_INVALID;
    *provider = (struct e1000_npcap_provider){0};
    provider->api = *api;
    provider->api_context = context;
    provider->ready = true;
    return E1000_HOST_PACKET_OK;
}

#ifdef _WIN32
typedef int (__cdecl *pcap_findalldevs_fn)(struct e1000_npcap_if **, char *);
typedef void (__cdecl *pcap_freealldevs_fn)(struct e1000_npcap_if *);
typedef void *(__cdecl *pcap_open_live_fn)(const char *, int, int, int, char *);
typedef int (__cdecl *pcap_setnonblock_fn)(void *, int, char *);
typedef int (__cdecl *pcap_datalink_fn)(void *);
typedef int (__cdecl *pcap_sendpacket_fn)(void *, const unsigned char *, int);
typedef int (__cdecl *pcap_next_ex_fn)(void *, const struct e1000_npcap_pkthdr **,
                                      const unsigned char **);
struct e1000_npcap_bpf_program {
    unsigned int instruction_count;
    void *instructions;
};
typedef int (__cdecl *pcap_compile_fn)(void *,
    struct e1000_npcap_bpf_program *, const char *, int, uint32_t);
typedef int (__cdecl *pcap_setfilter_fn)(void *,
    struct e1000_npcap_bpf_program *);
typedef void (__cdecl *pcap_freecode_fn)(struct e1000_npcap_bpf_program *);
typedef const char *(__cdecl *pcap_geterr_fn)(void *);
typedef void (__cdecl *pcap_close_fn)(void *);

static HMODULE load_pcap_library(const char *requested) {
    if (requested && requested[0]) {
        if (strchr(requested, '\\') || strchr(requested, '/'))
            return LoadLibraryExA(requested, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
        return LoadLibraryA(requested);
    }
    /* Npcap documents System32\\Npcap as its default DLL directory. Load that
     * full path first so an older WinPcap DLL in System32 cannot take priority
     * when both products are installed. The simple-name fallback preserves
     * compatibility with Npcap's WinPcap-compatible installation and WinPcap. */
    char path[MAX_PATH];
    UINT length = GetSystemDirectoryA(path, MAX_PATH);
    if (length && length < MAX_PATH) {
        static const char suffix[] = "\\Npcap\\wpcap.dll";
        if ((size_t)length + sizeof suffix <= sizeof path) {
            memcpy(path + length, suffix, sizeof suffix);
            HMODULE library = LoadLibraryExA(path, NULL,
                                              LOAD_WITH_ALTERED_SEARCH_PATH);
            if (library) return library;
        }
    }
    return LoadLibraryA("wpcap.dll");
}

static int native_find(void *context, struct e1000_npcap_if **devices,
                       char *error_buffer) {
    struct e1000_npcap_provider *p = context;
    pcap_findalldevs_fn fn = (pcap_findalldevs_fn)GetProcAddress(
        (HMODULE)p->library, "pcap_findalldevs");
    return fn ? fn(devices, error_buffer) : -1;
}

static void native_free(void *context, struct e1000_npcap_if *devices) {
    struct e1000_npcap_provider *p = context;
    pcap_freealldevs_fn fn = (pcap_freealldevs_fn)GetProcAddress(
        (HMODULE)p->library, "pcap_freealldevs");
    if (fn) fn(devices);
}

static void *native_open_live(void *context, const char *name, int snaplen,
                              int promiscuous, int timeout_ms,
                              char *error_buffer) {
    struct e1000_npcap_provider *p = context;
    pcap_open_live_fn fn = (pcap_open_live_fn)GetProcAddress(
        (HMODULE)p->library, "pcap_open_live");
    return fn ? fn(name, snaplen, promiscuous, timeout_ms, error_buffer) : NULL;
}

static int native_set_nonblocking(void *context, void *capture, int enabled,
                                  char *error_buffer) {
    struct e1000_npcap_provider *p = context;
    pcap_setnonblock_fn fn = (pcap_setnonblock_fn)GetProcAddress(
        (HMODULE)p->library, "pcap_setnonblock");
    return fn ? fn(capture, enabled, error_buffer) : -1;
}

static int native_get_datalink(void *context, void *capture) {
    struct e1000_npcap_provider *p = context;
    pcap_datalink_fn fn = (pcap_datalink_fn)GetProcAddress(
        (HMODULE)p->library, "pcap_datalink");
    return fn ? fn(capture) : -1;
}

static int native_send(void *context, void *capture, const uint8_t *frame,
                       int length) {
    struct e1000_npcap_provider *p = context;
    pcap_sendpacket_fn fn = (pcap_sendpacket_fn)GetProcAddress(
        (HMODULE)p->library, "pcap_sendpacket");
    return fn ? fn(capture, frame, length) : -1;
}

static int native_next(void *context, void *capture,
                       const struct e1000_npcap_pkthdr **header,
                       const uint8_t **frame) {
    struct e1000_npcap_provider *p = context;
    pcap_next_ex_fn fn = (pcap_next_ex_fn)GetProcAddress(
        (HMODULE)p->library, "pcap_next_ex");
    return fn ? fn(capture, header, frame) : -1;
}

static int native_set_capture_filter(void *context, void *capture,
                                     const char *expression,
                                     char *error_buffer) {
    struct e1000_npcap_provider *p = context;
    HMODULE library = (HMODULE)p->library;
    pcap_compile_fn compile = (pcap_compile_fn)GetProcAddress(
        library, "pcap_compile");
    pcap_setfilter_fn setfilter = (pcap_setfilter_fn)GetProcAddress(
        library, "pcap_setfilter");
    pcap_freecode_fn freecode = (pcap_freecode_fn)GetProcAddress(
        library, "pcap_freecode");
    pcap_geterr_fn geterr = (pcap_geterr_fn)GetProcAddress(
        library, "pcap_geterr");
    if (!compile || !setfilter || !freecode || !capture || !expression ||
        !expression[0]) {
        if (error_buffer) {
            static const char message[] = "Npcap BPF API or arguments unavailable";
            memcpy(error_buffer, message, sizeof message);
        }
        return -1;
    }

    struct e1000_npcap_bpf_program program = {0};
    if (compile(capture, &program, expression, 1, UINT32_MAX) != 0) {
        const char *error = geterr ? geterr(capture) : NULL;
        if (error_buffer) {
            const char *message = error && error[0] ? error :
                "pcap_compile failed";
            size_t length = strlen(message);
            if (length >= E1000_NPCAP_ERRBUF_SIZE)
                length = E1000_NPCAP_ERRBUF_SIZE - 1;
            memcpy(error_buffer, message, length);
            error_buffer[length] = 0;
        }
        return -1;
    }

    int result = setfilter(capture, &program);
    /* pcap_freecode is valid after compile success, whether installation
     * succeeds or fails. The capture handle owns its active filter copy. */
    freecode(&program);
    if (result != 0 && error_buffer) {
        const char *error = geterr ? geterr(capture) : NULL;
        const char *message = error && error[0] ? error :
            "pcap_setfilter failed";
        size_t length = strlen(message);
        if (length >= E1000_NPCAP_ERRBUF_SIZE)
            length = E1000_NPCAP_ERRBUF_SIZE - 1;
        memcpy(error_buffer, message, length);
        error_buffer[length] = 0;
    }
    return result;
}

static void native_close(void *context, void *capture) {
    struct e1000_npcap_provider *p = context;
    pcap_close_fn fn = (pcap_close_fn)GetProcAddress(
        (HMODULE)p->library, "pcap_close");
    if (fn) fn(capture);
}
#endif

enum e1000_host_packet_result e1000_npcap_provider_load(
    struct e1000_npcap_provider *provider, const char *dll_path) {
    if (!provider || provider->ready || provider->library ||
        provider->open_handles)
        return E1000_HOST_PACKET_INVALID;
#ifdef _WIN32
    HMODULE library = load_pcap_library(dll_path);
    if (!library) {
        set_error(provider, "Could not load the installed wpcap-compatible DLL");
        return E1000_HOST_PACKET_UNSUPPORTED;
    }
    static const char *required[] = {
        "pcap_findalldevs", "pcap_freealldevs", "pcap_open_live",
        "pcap_setnonblock", "pcap_datalink", "pcap_sendpacket",
        "pcap_next_ex", "pcap_compile", "pcap_setfilter", "pcap_freecode",
        "pcap_geterr", "pcap_close"
    };
    for (size_t i = 0; i < sizeof required / sizeof required[0]; ++i) {
        if (!GetProcAddress(library, required[i])) {
            FreeLibrary(library);
            set_error(provider, "The DLL is missing a required pcap API export");
            return E1000_HOST_PACKET_UNSUPPORTED;
        }
    }
    provider->library = library;
    provider->api = (struct e1000_npcap_api){
        native_find, native_free, native_open_live, native_set_nonblocking,
        native_get_datalink, native_send, native_next,
        native_set_capture_filter, native_close
    };
    provider->api_context = provider;
    provider->ready = true;
    set_error(provider, "");
    return E1000_HOST_PACKET_OK;
#else
    (void)dll_path;
    set_error(provider, "Npcap dynamic loading is available only on Windows");
    return E1000_HOST_PACKET_UNSUPPORTED;
#endif
}

enum e1000_host_packet_result e1000_npcap_provider_unload(
    struct e1000_npcap_provider *provider) {
    if (!provider) return E1000_HOST_PACKET_INVALID;
    if (provider->open_handles) return E1000_HOST_PACKET_INVALID;
#ifdef _WIN32
    if (provider->library && !FreeLibrary((HMODULE)provider->library)) {
        set_error(provider, "FreeLibrary failed while unloading wpcap.dll");
        return E1000_HOST_PACKET_IO_ERROR;
    }
#endif
    *provider = (struct e1000_npcap_provider){0};
    return E1000_HOST_PACKET_OK;
}

const char *e1000_npcap_provider_error(
    const struct e1000_npcap_provider *provider) {
    return provider ? provider->last_error : "invalid provider";
}

enum e1000_host_packet_result e1000_npcap_provider_install_filter(
        struct e1000_npcap_provider *provider, void *capture,
        const char *expression) {
    if (!provider || !provider->ready || !capture || !expression ||
        !expression[0] || !provider->api.set_capture_filter ||
        !provider->open_handles || capture != provider->active_capture)
        return E1000_HOST_PACKET_INVALID;
    char error[E1000_NPCAP_ERRBUF_SIZE] = {0};
    if (provider->api.set_capture_filter(provider->api_context, capture,
            expression, error) != 0) {
        set_error(provider, error[0] ? error : "Could not install Npcap BPF filter");
        return E1000_HOST_PACKET_IO_ERROR;
    }
    set_error(provider, "");
    return E1000_HOST_PACKET_OK;
}

static enum e1000_host_packet_result npcap_open(void *context,
                                                const char *adapter,
                                                void **out_handle) {
    struct e1000_npcap_provider *provider = context;
    if (!provider || !provider->ready || !adapter || !adapter[0] ||
        !out_handle || provider->open_handles)
        return E1000_HOST_PACKET_UNSUPPORTED;
    struct e1000_npcap_if *devices = NULL;
    char error[E1000_NPCAP_ERRBUF_SIZE] = {0};
    if (provider->api.find_all_devices(provider->api_context, &devices,
                                       error) != 0) {
        if (devices)
            provider->api.free_all_devices(provider->api_context, devices);
        set_error(provider, error[0] ? error : "pcap_findalldevs failed");
        return E1000_HOST_PACKET_IO_ERROR;
    }
    bool found = false;
    for (struct e1000_npcap_if *it = devices; it; it = it->next) {
        if (it->name && strcmp(it->name, adapter) == 0) {
            /* pcap_if_t PCAP_IF_LOOPBACK. A loopback capture is local traffic,
             * not an external network attachment for this virtual NIC. */
            if (it->flags & UINT32_C(0x00000001)) {
                provider->api.free_all_devices(provider->api_context, devices);
                set_error(provider, "Requested adapter is loopback, not external Ethernet");
                return E1000_HOST_PACKET_UNSUPPORTED;
            }
            if (found) {
                provider->api.free_all_devices(provider->api_context, devices);
                set_error(provider, "Adapter name was not unique");
                return E1000_HOST_PACKET_UNSUPPORTED;
            }
            found = true;
        }
    }
    if (devices) provider->api.free_all_devices(provider->api_context, devices);
    if (!found) {
        set_error(provider, "Requested Npcap adapter was not found");
        return E1000_HOST_PACKET_ADAPTER_NOT_FOUND;
    }
    void *capture = provider->api.open_live(provider->api_context, adapter,
                                             (int)E1000_HOST_PACKET_MAX, 1, 1,
                                             error);
    if (!capture) {
        set_error(provider, error[0] ? error : "pcap_open_live failed");
        return E1000_HOST_PACKET_IO_ERROR;
    }
    error[0] = 0;
    if (provider->api.set_nonblocking(provider->api_context, capture, 1,
                                      error) != 0) {
        provider->api.close_capture(provider->api_context, capture);
        set_error(provider, error[0] ? error : "pcap_setnonblock failed");
        return E1000_HOST_PACKET_IO_ERROR;
    }
    /* pcap adapters can expose non-Ethernet link types (for example, raw
     * 802.11 plus Radiotap). This model only accepts DLT_EN10MB. */
    if (provider->api.get_datalink(provider->api_context, capture) != 1) {
        provider->api.close_capture(provider->api_context, capture);
        set_error(provider, "Npcap adapter does not expose Ethernet DLT_EN10MB");
        return E1000_HOST_PACKET_UNSUPPORTED;
    }
    provider->active_capture = capture;
    provider->open_handles++;
    *out_handle = capture;
    set_error(provider, "");
    return E1000_HOST_PACKET_OK;
}

static enum e1000_host_packet_result npcap_send(void *context, void *handle,
                                                const uint8_t *frame,
                                                size_t length) {
    struct e1000_npcap_provider *provider = context;
    if (!provider || !provider->ready || !handle || !frame || !length ||
        length > E1000_HOST_PACKET_MAX || length > INT_MAX)
        return E1000_HOST_PACKET_INVALID;
    if (provider->api.send_packet(provider->api_context, handle, frame,
                                  (int)length) != 0) {
        set_error(provider, "pcap_sendpacket failed");
        return E1000_HOST_PACKET_IO_ERROR;
    }
    return E1000_HOST_PACKET_OK;
}

static enum e1000_host_packet_result npcap_receive(
    void *context, void *handle, uint8_t *frame, size_t capacity,
    struct e1000_host_frame *result) {
    struct e1000_npcap_provider *provider = context;
    if (!provider || !provider->ready || !handle || !frame || !capacity ||
        capacity > E1000_HOST_PACKET_MAX || !result)
        return E1000_HOST_PACKET_INVALID;
    const struct e1000_npcap_pkthdr *header = NULL;
    const uint8_t *captured = NULL;
    int status = provider->api.next_packet(provider->api_context, handle,
                                            &header, &captured);
    if (status == 0) return E1000_HOST_PACKET_WOULD_BLOCK;
    if (status != 1 || !header || !captured || !header->captured_length) {
        set_error(provider, status == -2 ? "Live capture returned EOF" :
                                         "pcap_next_ex failed or returned invalid data");
        return E1000_HOST_PACKET_IO_ERROR;
    }
    if (header->captured_length != header->packet_length) {
        set_error(provider, "Captured Ethernet frame is truncated; no prefix delivered");
        return E1000_HOST_PACKET_TRUNCATED;
    }
    if (header->captured_length > E1000_HOST_PACKET_MAX)
        return E1000_HOST_PACKET_INVALID;
    if (header->captured_length > capacity)
        return E1000_HOST_PACKET_BUFFER_TOO_SMALL;
    memcpy(frame, captured, header->captured_length);
    *result = (struct e1000_host_frame){header->captured_length,
                                        E1000_HOST_FCS_UNKNOWN};
    return E1000_HOST_PACKET_OK;
}

static void npcap_close(void *context, void *handle) {
    struct e1000_npcap_provider *provider = context;
    if (!provider || !handle || !provider->ready) return;
    provider->api.close_capture(provider->api_context, handle);
    if (provider->active_capture == handle) provider->active_capture = NULL;
    if (provider->open_handles) provider->open_handles--;
}

const struct e1000_host_packet_ops *e1000_npcap_host_packet_ops(void) {
    static const struct e1000_host_packet_ops ops = {
        npcap_open, npcap_send, npcap_receive, npcap_close
    };
    return &ops;
}
