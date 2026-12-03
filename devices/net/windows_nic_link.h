#ifndef CROS_WINDOWS_NIC_LINK_H
#define CROS_WINDOWS_NIC_LINK_H

#include <stdbool.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>

enum windows_nic_link_state {
    WINDOWS_NIC_LINK_UNKNOWN = 0,
    WINDOWS_NIC_LINK_DOWN,
    WINDOWS_NIC_LINK_UP
};

struct windows_nic_link_api {
    NETIO_STATUS (WINAPI *resolve)(const GUID *, NET_LUID *);
    NETIO_STATUS (WINAPI *read_row)(MIB_IF_ROW2 *);
};

/* Pass NULL for the native IP Helper API. Accepts a NUL-terminated
 * Npcap adapter name in the form \Device\NPF_{GUID}. */
enum windows_nic_link_state windows_nic_link_query(
    const char *adapter, const struct windows_nic_link_api *api);

#endif
