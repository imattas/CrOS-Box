#include "../devices/net/windows_nic_link.h"

#include <assert.h>
#include <stdio.h>

static const GUID expected = {
    0x1234abcd, 0x5678, 0x9abc, {0xde, 0xf0, 0x12, 0x34, 0x56, 0x78, 0x9a, 0xbc}
};
static unsigned resolves, reads;
static bool fail_resolve, fail_read, wrong_guid, zero_luid;
static IF_OPER_STATUS oper = IfOperStatusUp;
static NET_IF_MEDIA_CONNECT_STATE media = MediaConnectStateConnected;

static NETIO_STATUS WINAPI resolve(const GUID *guid, NET_LUID *luid)
{
    ++resolves;
    assert(IsEqualGUID(guid, &expected));
    luid->Value = zero_luid ? 0 : 0x1234;
    return fail_resolve ? ERROR_NOT_FOUND : NO_ERROR;
}

static NETIO_STATUS WINAPI read_row(MIB_IF_ROW2 *row)
{
    ++reads;
    assert(row->InterfaceLuid.Value == 0x1234 && row->InterfaceIndex == 0);
    row->InterfaceGuid = expected;
    if (wrong_guid) row->InterfaceGuid.Data1 ^= 1;
    row->OperStatus = oper;
    row->MediaConnectState = media;
    return fail_read ? ERROR_FILE_NOT_FOUND : NO_ERROR;
}

int main(void)
{
    const char *adapter = "\\Device\\NPF_{1234AbCd-5678-9abC-DeF0-123456789AbC}";
    const struct windows_nic_link_api api = {resolve, read_row};
    const struct windows_nic_link_api incomplete = {resolve, NULL};
    const char *invalid[] = {
        NULL, "", "\\Device\\NPF_Loopback", "\\Device\\NPF_{",
        "\\Device\\NPF_{1234AbCd-5678-9abC-DeF0-123456789AbG}",
        "\\Device\\NPF_{1234AbCd+5678-9abC-DeF0-123456789AbC}",
        "\\Device\\NPF_{1234AbCd-5678-9abC-DeF0-123456789AbC}x",
        "\\Device\\NPF_{00000000-0000-0000-0000-000000000000}",
        "{1234AbCd-5678-9abC-DeF0-123456789AbC}"
    };
    for (size_t i = 0; i < sizeof invalid / sizeof invalid[0]; ++i)
        assert(windows_nic_link_query(invalid[i], &api) == WINDOWS_NIC_LINK_UNKNOWN);
    assert(windows_nic_link_query(adapter, &incomplete) == WINDOWS_NIC_LINK_UNKNOWN);
    assert(resolves == 0 && reads == 0);

    assert(windows_nic_link_query(adapter, &api) == WINDOWS_NIC_LINK_UP);
    media = MediaConnectStateDisconnected;
    assert(windows_nic_link_query(adapter, &api) == WINDOWS_NIC_LINK_DOWN);
    media = MediaConnectStateUnknown;
    assert(windows_nic_link_query(adapter, &api) == WINDOWS_NIC_LINK_UNKNOWN);
    media = MediaConnectStateConnected;
    oper = IfOperStatusDown;
    assert(windows_nic_link_query(adapter, &api) == WINDOWS_NIC_LINK_DOWN);
    oper = IfOperStatusUnknown;
    assert(windows_nic_link_query(adapter, &api) == WINDOWS_NIC_LINK_UNKNOWN);
    oper = IfOperStatusUp;
    fail_read = true;
    assert(windows_nic_link_query(adapter, &api) == WINDOWS_NIC_LINK_UNKNOWN);
    fail_read = false;
    wrong_guid = true;
    assert(windows_nic_link_query(adapter, &api) == WINDOWS_NIC_LINK_UNKNOWN);
    wrong_guid = false;
    fail_resolve = true;
    assert(windows_nic_link_query(adapter, &api) == WINDOWS_NIC_LINK_UNKNOWN);
    fail_resolve = false;
    zero_luid = true;
    assert(windows_nic_link_query(adapter, &api) == WINDOWS_NIC_LINK_UNKNOWN);
    assert(resolves == 9 && reads == 7);
    assert(windows_nic_link_query(invalid[2], NULL) == WINDOWS_NIC_LINK_UNKNOWN);
    puts("Windows NIC carrier GUID resolution, status transitions and API failures passed");
    return 0;
}
