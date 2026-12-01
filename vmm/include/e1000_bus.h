#ifndef CROS_E1000_BUS_H
#define CROS_E1000_BUS_H
#include "e1000_identity.h"
#include "e1000_interrupt.h"
#include "e1000_filter.h"
#include "e1000_mdic.h"
#include "e1000_rx_dma.h"
#include "e1000_rx_completion.h"
#include "e1000_tx_dma.h"
#include "e1000_tx_completion.h"
#include "e1000_rx_control.h"
#include "pci_memory_bar.h"
/* Partial EM revision-02 bus adapter, not a complete enumeratable PCI function.
 * Advertises a 64-byte I/O BAR; only offsets 0/4 have implemented semantics.
 * Owner supplies
 * device lifecycle, remaining PCI capabilities, flash backing, address collision policy and
 * actual interrupt routing. Objects remain stationary and calls serialized.
 * Unhandled accesses must stop in the owner; they are not reads of zero. */
struct e1000_status_inputs {
    bool pci66,full_duplex,link_up,tx_paused;
    unsigned speed_code,asd_code; /* Raw two-bit hardware indications, not Mbps. */
};
struct e1000_bus {
    struct e1000_identity identity;
    struct e1000_eecd *eeprom;
    struct e1000_interrupt *interrupt;
    struct e1000_mdic *mdic; /* Optional stationary transport; same interrupt owner. */
    struct e1000_rx_ring *rx_ring;
    const bool *rx_enabled,*rx_programming;
    unsigned rx_base_known;
    struct e1000_tx_ring *tx_ring;
    const bool *tx_enabled,*tx_programming;
    unsigned tx_base_known;
    struct e1000_rx_control rx_control;
    struct pci_memory_bar registers;
    struct pci_memory_bar flash;
    uint32_t rom_base;
    bool rom_enabled;
    struct e1000_filter filters;
    uint32_t io_base,io_address;
    uint16_t command;
    uint16_t pci_errors;
    uint16_t pcix_command; /* Conventional PCI: visible storage, no PCI-X engine. */
    uint32_t pcix_status;  /* Read-only requester identity snapshot. */
    uint32_t msi_address,msi_upper_address;
    uint16_t msi_data;
    bool status_known;
    uint32_t mac_status;
    uint32_t tx_control;
    uint32_t device_control;
    uint32_t management_control;
    uint32_t packet_buffer_allocation;
    uint32_t wake_control,wakeup_filter,wakeup_status;
    uint32_t led_control;
    uint32_t vlan_ether_type;
    uint32_t flow_control_type;
    uint32_t flow_control_address_high;
    uint32_t flow_control_address_low;
    uint32_t flow_control_transmit_timer;
    uint32_t flow_control_receive_threshold_low;
    uint32_t flow_control_receive_threshold_high;
    uint32_t tx_descriptor_control;
    uint32_t crc_error_count,alignment_error_count,symbol_error_count,receive_error_count;
    uint32_t missed_packet_count;
    uint32_t single_collision_count,excessive_collision_count,multiple_collision_count;
    uint32_t late_collision_count,collision_count;
    uint32_t defer_count,tx_no_crs_count,sequence_error_count,carrier_extension_error_count,receive_length_error_count;
    /* Documented R/clr statistics from XONRXC through TSCTFC (0x4048-0x40fc). */
    uint32_t statistics[46];
    uint32_t adaptive_interframe_throttle;
    uint32_t transmit_interpacket_gap;
    uint32_t tx_interrupt_delay;
    uint32_t tx_absolute_delay;
    uint32_t rx_interrupt_delay;
    uint32_t rx_absolute_delay;
    uint32_t rx_checksum_control;
    /* Initial software configuration is zero; this is not a PCI reset model.
     * Interrupt Line is routing metadata, never a request to assert an IRQ. */
    uint8_t cache_line,latency,interrupt_line;
};
enum e1000_bus_result {E1000_BUS_OK,E1000_BUS_NO_DECODE,E1000_BUS_UNSUPPORTED};
bool e1000_bus_init(struct e1000_bus *,struct e1000_eecd *,struct e1000_interrupt *,
                   const struct e1000_ids *,uint64_t memory_base,uint32_t io_base);
bool e1000_bus_config_read(struct e1000_bus *,unsigned,unsigned,uint32_t *);
bool e1000_bus_config_write(struct e1000_bus *,unsigned,unsigned,uint32_t);
/* Record completed conventional-PCI bus observations, not requests to generate
 * bus signals: bits 11 target-abort signaled, 12 target-abort received,
 * 13 master-abort received (non-Special-Cycle), 15 parity error detected.
 * Owner must supply actual transaction evidence. Emulator unsupported accesses
 * are NOT bus errors. PERR/SERR generation is unsupported and rejects atomically.
 * BME gates transaction initiation, not receipt of an already-issued completion. */
bool e1000_bus_record_pci_errors(struct e1000_bus *,uint16_t observed);
bool e1000_bus_master(const struct e1000_bus *);
bool e1000_bus_bind_mdic(struct e1000_bus *,struct e1000_mdic *);
/* Advance one owner-scheduled MDIC transaction. No PHY timing or backend is
 * synthesized; an absent binding is an explicit failure. */
bool e1000_bus_service(struct e1000_bus *);
/* Optional stationary receive ring and actual lifecycle signals. The owner
 * supplies known length/head/tail values; base halves remain unknown until
 * programmed. programming means a genuine safe post-reset setup window, not
 * merely !enabled. No RCTL/reset implementation or transition is implied.
 * Both signals and the ring remain frozen during each bus/DMA operation.
 * RCTL/RSRPD are exposed through the bus-owned control state; receive
 * readiness requires the documented RCTL.EN bit as well as the owner’s
 * external reset/setup lifecycle signal. */
bool e1000_bus_bind_rx_ring(struct e1000_bus *,struct e1000_rx_ring *,
                           const bool *enabled,const bool *programming);
/* Necessary gate for owner-initiated RX DMA: both base halves programmed,
 * receiver enabled, setup window closed, PCI BME set, coherent ring geometry.
 * Ingress, RAM validation and interrupt controls remain additional gates. */
bool e1000_bus_rx_ready(const struct e1000_bus *);
/* Deliver one owner-supplied ingress frame through the bus-owned RX lifecycle.
 * The caller supplies the actual guest memory and packet metadata; this API
 * does not synthesize link state or provide a host networking backend. */
bool e1000_bus_receive_packet(struct e1000_bus *,struct guest_memory *,
                              const uint8_t *,size_t,
                              const struct e1000_rx_metadata *,
                              const struct e1000_rx_notification *);
bool e1000_bus_bind_tx_ring(struct e1000_bus *,struct e1000_tx_ring *,
                           const bool *enabled,const bool *programming);
bool e1000_bus_tx_ready(const struct e1000_bus *);
/* Deliver one owner-supplied TX queue operation through descriptor DMA and
 * completion publication. The sink owns external packet delivery. */
bool e1000_bus_transmit(struct e1000_bus *,struct guest_memory *,
                        e1000_tx_sink,void *);
/* Supply actual modeled MAC/PHY signals. First call establishes a baseline,
 * later LU transitions publish LSC. M66EN is fixed until fresh initialization.
 * This is not a PHY, autonegotiation, timer, reset or link-success shortcut. */
bool e1000_bus_status_inputs(struct e1000_bus *,const struct e1000_status_inputs *);
enum e1000_bus_result e1000_bus_mmio_read(struct e1000_bus *,uint64_t,unsigned,uint32_t *);
enum e1000_bus_result e1000_bus_mmio_write(struct e1000_bus *,uint64_t,unsigned,uint32_t);
enum e1000_bus_result e1000_bus_io_read(struct e1000_bus *,uint32_t,unsigned,uint32_t *);
enum e1000_bus_result e1000_bus_io_write(struct e1000_bus *,uint32_t,unsigned,uint32_t);
#endif
