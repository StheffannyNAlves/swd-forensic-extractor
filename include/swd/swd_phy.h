/**
 * DOMAIN: Exclusive Core 1.
 * All functions in this layer access GPIO via SIO (0xD0000000)
 * with single-cycle deterministic latency.
 * NEVER call these functions from Core 0.
 */

#ifndef SWD_PHY_H
#define SWD_PHY_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Configures GPIO_OE and initial SWD idle state.
 *
 * Sets SWCLK = LOW and SWDIO = HIGH (ADIv5 §B4.3.1). Must be called once
 * at Core 1 startup before any SWD operation. Not thread-safe.
 */
void swd_phy_init(void);

/**
 * @brief Transmits a single bit over the SWD bus.
 *
 * @param bit Bit value (must be strictly 0 or 1; used directly in branchless path).
 *
 * Timing: SWDIO is driven before the SWCLK rising edge, where the target samples
 * (ADIv5 §B4.3.2). Current frequency: ~104 kHz @ 125 MHz sysclk (200-iteration
 * half-cycle loops in swd_phy.S).
 */
void writebit(uint32_t bit);

/**
 * @brief Samples a single bit driven by the target on SWDIO.
 *
 * Releases SWDIO (input) and reads SIO_GPIO_IN at the end of the SWCLK LOW
 * half-cycle, before the rising edge (aligned with ADIv5 / CMSIS-DAP SW_DP.c).
 *
 * @return Bit value (0 or 1).
 */
uint32_t readbit(void);

/**
 * @brief Issues an SWD line reset sequence (64 cycles HIGH + 8 cycles LOW).
 */
void line_reset(void);

/**
 * @brief Releases SWDIO (high-Z) and generates 1 turnaround cycle (host -> target).
 *
 * Call before reading bits from the target (e.g., ACK and RDATA phases).
 * (ADIv5 §B4.3.3 — default turnaround = 1 cycle.)
 */
void turnaround_host_to_target(void);

/**
 * @brief Generates 1 turnaround cycle and re-enables SWDIO as output (target -> host).
 *
 * Call after the last bit read from the target, before driving SWDIO again.
 */
void turnaround_target_to_host(void);

#ifdef __cplusplus
}
#endif

#endif /* SWD_PHY_H */
