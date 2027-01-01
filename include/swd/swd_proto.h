#ifndef SWD_PROTO_H
#define SWD_PROTO_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define DP_ABORT_CLEAR_ALL 0x0000001EU
#define CORE0_INSTANCE_ID 0x01002927
#define CORE1_INSTANCE_ID 0x11002927
#define RESCUE_INSTANCE_ID 0xF1002927
#define DP_REG_DPIDR 0x00
#define DP_REG_ABORT 0x00
#define DP_REG_CTRL_STAT 0x04
#define DP_REG_SELECT 0x08
#define DP_REG_RDBUFF 0x0C
#define DP_REG_DLPIDR 0x04
#define DP_SELECT_BANK_DLPIDR 0x00000003U
#define DP_SELECT_BANK_DEFAULT 0x00000000U
#define AP_REG_CSW 0x00
#define AP_REG_TAR 0x04
#define AP_REG_DRW 0x0C
#define AP_REG_IDR 0x0C
#define CORTEX_REG_DHCSR 0xE000EDF0U
#define DHCSR_DBGKEY 0xA05F0000U
#define DHCSR_C_DEBUGEN (1U << 0)
#define DHCSR_C_HALT (1U << 1)
#define DHCSR_S_HALT (1U << 17)
#define DPIDR_EXPECTED 0x0BC12477U
#define AP_CSW_WORD_NO_INC 0x23000002U
#define AP_CSW_WORD_INC 0x23000012U
#define CDBGPWRUPREQ 0x10000000U
#define CDBGPWRUPACK 0x20000000U

typedef enum { SWD_OK = 0, SWD_WAIT, SWD_FAULT, SWD_PARITY_ERR, SWD_PROTO_ERR } swd_status_t;

void swd_enter_swd_mode(void);

void swd_write_targetsel(uint32_t target_id);
swd_status_t swd_read_dlpidr(uint32_t *out_dlpidr);
swd_status_t swd_dp_power_up(uint32_t *out_ctrl_stat);
swd_status_t swd_read(uint8_t apndp, uint8_t addr, uint32_t *out_data);
swd_status_t swd_write(uint8_t apndp, uint8_t addr, uint32_t data_to_write);
swd_status_t swd_ap_read_idr(uint32_t *out_idr);
swd_status_t swd_mem_init(void);
swd_status_t swd_mem_read32(uint32_t addr, uint32_t *out_val);
swd_status_t swd_mem_write32(uint32_t addr, uint32_t val);
swd_status_t swd_select_target(uint32_t target_id, uint32_t *out_dpidr);
swd_status_t swd_mem_read_block(uint32_t addr, uint32_t *out_buf, uint32_t word_count);
swd_status_t swd_clean_erros(void);
swd_status_t swd_rescue_reset(uint32_t *out_dpidr);
uint32_t swd_read_idcode(void);

void swd_wake_dormant(void);

#ifdef __cplusplus
}
#endif

#endif
