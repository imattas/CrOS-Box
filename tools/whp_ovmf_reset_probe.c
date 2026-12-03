/* Execute the immutable CODE region of the QEMU v9.2.0 EDK2 X64 firmware.
 * The Python test pins the artifact and bounds WHP execution time. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhvplatform.h>
#include <stdint.h>
#include <stdio.h>

#define CODE_SIZE 3653632u
#define RAM_SIZE (64u << 20)
#define REQUIRE(call) do { HRESULT hr = (call); if (FAILED(hr)) { \
    fprintf(stderr, "%s failed: %08lx\n", #call, (unsigned long)hr); goto done; } } while (0)

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    int result = 1;
    WHV_PARTITION_HANDLE partition = NULL;
    BOOL vp = FALSE;
    unsigned char *rom = VirtualAlloc(NULL, CODE_SIZE, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    void *ram = VirtualAlloc(NULL, RAM_SIZE, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    FILE *file = fopen(argv[1], "rb");
    if (!rom || !ram || !file) goto done;
    if (fread(rom, 1, CODE_SIZE, file) != CODE_SIZE || fgetc(file) != EOF || ferror(file)) goto done;

    const UINT32 count = 1;
    REQUIRE(WHvCreatePartition(&partition));
    REQUIRE(WHvSetPartitionProperty(partition, WHvPartitionPropertyCodeProcessorCount, &count, sizeof count));
    REQUIRE(WHvSetupPartition(partition));
    REQUIRE(WHvMapGpaRange(partition, rom, UINT64_C(0x100000000) - CODE_SIZE, CODE_SIZE,
                           WHvMapGpaRangeFlagRead | WHvMapGpaRangeFlagExecute));
    REQUIRE(WHvMapGpaRange(partition, ram, 0, RAM_SIZE,
                           WHvMapGpaRangeFlagRead | WHvMapGpaRangeFlagWrite | WHvMapGpaRangeFlagExecute));
    REQUIRE(WHvCreateVirtualProcessor(partition, 0, 0));
    vp = TRUE;
    WHV_REGISTER_NAME names[] = {WHvX64RegisterCs, WHvX64RegisterRip, WHvX64RegisterCr0, WHvX64RegisterRflags};
    WHV_REGISTER_VALUE reset[4] = {0};
    reset[0].Segment.Base = 0xffff0000;
    reset[0].Segment.Limit = 0xffff;
    reset[0].Segment.Selector = 0xf000;
    reset[0].Segment.Attributes = 0x9b;
    reset[1].Reg64 = 0xfff0;
    reset[2].Reg64 = 0x60000010;
    reset[3].Reg64 = 2;
    REQUIRE(WHvSetVirtualProcessorRegisters(partition, 0, names, 4, reset));
    WHV_RUN_VP_EXIT_CONTEXT out = {0};
    REQUIRE(WHvRunVirtualProcessor(partition, 0, &out, sizeof out));
    printf("reset=fffffff0 exit=%x csbase=%llx rip=%llx", (unsigned)out.ExitReason,
           (unsigned long long)out.VpContext.Cs.Base, (unsigned long long)out.VpContext.Rip);
    if (out.ExitReason == WHvRunVpExitReasonX64IoPortAccess)
        printf(" port=%04x write=%u width=%u", out.IoPortAccess.PortNumber,
               out.IoPortAccess.AccessInfo.IsWrite, out.IoPortAccess.AccessInfo.AccessSize);
    if (out.ExitReason == WHvRunVpExitReasonMemoryAccess)
        printf(" gpa=%llx access=%u", (unsigned long long)out.MemoryAccess.Gpa,
               out.MemoryAccess.AccessInfo.AccessType);
    puts("");
    result = 0;
done:
    if (file) fclose(file);
    if (vp) WHvDeleteVirtualProcessor(partition, 0);
    if (partition) WHvDeletePartition(partition);
    if (ram) VirtualFree(ram, 0, MEM_RELEASE);
    if (rom) VirtualFree(rom, 0, MEM_RELEASE);
    return result;
}
