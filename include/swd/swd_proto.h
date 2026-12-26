#ifndef SWD_PROTO_H
#define SWD_PROTO_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CORE0_INSTANCE_ID 0x01002927
#define CORE1_INSTANCE_ID 0x11002927
#define RESCUE_INSTANCE_ID 0xF1002927

/**
 * @brief Executes the full SWD v2 multidrop entry sequence.
 *
 * Flow: line_reset -> swd_wake_dormant -> line_reset -> TARGETSEL (0x01002927)
 * -> 2 idle cycles. Leaves the bus ready for the first DPIDR read.
 */
void swd_enter_swd_mode(void);

/**
 * @brief Executes a blind TARGETSEL write for SWD v2 multidrop.
 *
 * @param target_id 32-bit target ID (RP2040 Core 0: 0x01002927).
 */
void swd_write_targetsel(uint32_t target_id);

/**
 * @brief Reads a 32-bit value from a specific DP/AP register.
 *
 * @param apndp Access Port (1) or Debug Port (0).
 * @param addr  Register byte offset (uses bits [3:2] for A2/A3).
 * @param rnw   Transfer direction: Read (1) or Write (0).
 * @return 32-bit data read from the target, or 0xFFFFFFFF on ACK/parity error.
 */
uint32_t swd_read(uint8_t apndp, uint8_t addr, uint8_t rnw);

/**
 * @brief Writes a 32-bit value to a specific DP/AP register.
 *
 * @param apndp         Access Port (1) or Debug Port (0).
 * @param a2            Address bit 2.
 * @param a3            Address bit 3.
 * @param data_to_write 32-bit data to transmit.
 * @return ACK response from the target (0b001 = OK).
 */
uint8_t swd_write(uint8_t apndp, uint8_t a2, uint8_t a3, uint32_t data_to_write);

/**
 * @brief Reads the target identification register (DPIDR / IDCODE).
 *
 * @return 32-bit IDCODE of the connected chip, or 0xFFFFFFFF on error.
 */
uint32_t swd_read_idcode(void);

/**
 * @brief Wakes the target DAP from Dormant state into SWD mode (ADIv5.2 §B5.3).
 *
 * Sequence: 8 HIGH -> 128-bit Selection Alert -> 4 LOW -> 0x1A LSB-first.
 */
void swd_wake_dormant(void);

#ifdef __cplusplus
}
#endif

#endif /* SWD_PROTO_H */
