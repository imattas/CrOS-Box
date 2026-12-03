#include "windows_nic_link.h"

#include <stdint.h>
#include <string.h>

static bool parse_adapter_guid(const char *adapter, GUID *guid)
{
    static const char prefix[] = "\\Device\\NPF_{";
    if (!adapter || strncmp(adapter, prefix, sizeof prefix - 1) != 0)
        return false;

    const char *cursor = adapter + sizeof prefix - 1;
    static const unsigned widths[] = {8, 4, 4, 2, 2, 2, 2, 2, 2, 2, 2};
    uint32_t parts[sizeof widths / sizeof widths[0]] = {0};
    bool nonzero = false;
    for (unsigned i = 0; i < sizeof widths / sizeof widths[0]; ++i) {
        if ((i == 1 || i == 2 || i == 3 || i == 5) && *cursor++ != '-')
            return false;
        for (unsigned j = 0; j < widths[i]; ++j) {
            unsigned char c = (unsigned char)*cursor++;
            unsigned digit;
            if (c >= '0' && c <= '9') digit = c - '0';
            else if (c >= 'a' && c <= 'f') digit = c - 'a' + 10;
            else if (c >= 'A' && c <= 'F') digit = c - 'A' + 10;
            else return false;
            parts[i] = (parts[i] << 4) | digit;
        }
        nonzero |= parts[i] != 0;
    }
    if (cursor[0] != '}' || cursor[1] != '\0' || !nonzero)
        return false;

    guid->Data1 = parts[0];
    guid->Data2 = (uint16_t)parts[1];
    guid->Data3 = (uint16_t)parts[2];
    for (unsigned i = 0; i < sizeof guid->Data4; ++i)
        guid->Data4[i] = (uint8_t)parts[i + 3];
    return true;
}

enum windows_nic_link_state windows_nic_link_query(
    const char *adapter, const struct windows_nic_link_api *api)
{
    static const struct windows_nic_link_api native_api = {
        ConvertInterfaceGuidToLuid, GetIfEntry2
    };
    if (!api) api = &native_api;

    GUID guid;
    if (!api->resolve || !api->read_row || !parse_adapter_guid(adapter, &guid))
        return WINDOWS_NIC_LINK_UNKNOWN;

    MIB_IF_ROW2 row = {0};
    if (api->resolve(&guid, &row.InterfaceLuid) != NO_ERROR ||
        !row.InterfaceLuid.Value ||
        api->read_row(&row) != NO_ERROR ||
        !IsEqualGUID(&guid, &row.InterfaceGuid))
        return WINDOWS_NIC_LINK_UNKNOWN;

    if (row.OperStatus == IfOperStatusUp &&
        row.MediaConnectState == MediaConnectStateConnected)
        return WINDOWS_NIC_LINK_UP;
    if (row.MediaConnectState == MediaConnectStateDisconnected ||
        row.OperStatus == IfOperStatusDown ||
        row.OperStatus == IfOperStatusLowerLayerDown ||
        row.OperStatus == IfOperStatusDormant ||
        row.OperStatus == IfOperStatusNotPresent ||
        row.OperStatus == IfOperStatusTesting)
        return WINDOWS_NIC_LINK_DOWN;
    return WINDOWS_NIC_LINK_UNKNOWN;
}
