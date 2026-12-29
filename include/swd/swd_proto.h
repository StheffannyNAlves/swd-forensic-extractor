#ifndef SWD_PROTO_H
#define SWD_PROTO_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CORE0_INSTANCE_ID 0x01002927
#define CORE1_INSTANCE_ID 0x11002927
#define RESCUE_INSTANCE_ID 0xF1002927

void swd_enter_swd_mode(void);

void swd_write_targetsel(uint32_t target_id);

uint32_t swd_read(uint8_t apndp, uint8_t addr, uint8_t rnw);

uint8_t swd_write(uint8_t apndp, uint8_t a2, uint8_t a3, uint32_t data_to_write);

uint32_t swd_read_idcode(void);

void swd_wake_dormant(void);

#ifdef __cplusplus
}
#endif

#endif
