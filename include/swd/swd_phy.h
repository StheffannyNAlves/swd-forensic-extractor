#ifndef SWD_PHY_H
#define SWD_PHY_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void swd_phy_init(void);

void writebit(uint32_t bit);

uint32_t readbit(void);

void line_reset(void);

void turnaround_host_to_target(void);

void turnaround_target_to_host(void);

#ifdef __cplusplus
}
#endif

#endif
