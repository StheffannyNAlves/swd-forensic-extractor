#include "core0/core0_tasks.h"
#include "app/app.h"
#include "app/dump_buffer.h"
#include "bsp/board.h"
#include "display/lcd.h"
#include "hardware/sync.h"
#include "hardware/watchdog.h"
#include "opcodes/ipc_opcodes.h"
#include "pico/multicore.h"
#include "pico/stdlib.h"
#include "platform/platform_init.h"
#include "swd/swd_phy.h"
#include "swd/swd_proto.h"
#include "target/regs.h"
#include "target/target_ctrl.h"
#include "transport/usb_transport.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define IDCODE_DISPLAY_HOLD_MS 5000
#ifndef DOLOS_LCD_DEMO_HOLD_MS
#define DOLOS_LCD_DEMO_HOLD_MS 0
#endif

static void lcd_hold_ms(uint32_t ms) {
    for (uint32_t elapsed = 0; elapsed < ms; elapsed += 10) {
        transport_usb_task();
        sleep_ms(10);
    }
}

typedef enum {
    BOOT,
    PLATFORM_INIT,
    RESCUE_RESET,
    ENTER_SWD,
    READ_IDCODE,
    DP_POWER_UP,
    MEM_PROBE,
    HALT_CORE,
    XIP_PROBE,
    RESUME_CORE,
    IDLE,
    ERROR,
    WATCHDOG_RESET
} fsm_state;

fsm_state current_state = BOOT;
bool is_lcd_ready = false;

static uint32_t ipc_cmd_simple(uint32_t cmd) {
    multicore_fifo_push_blocking(cmd);
    return multicore_fifo_pop_blocking();
}

static swd_status_t ipc_cmd_u32(uint32_t cmd, uint32_t *out_val) {
    multicore_fifo_push_blocking(cmd);
    uint32_t st = multicore_fifo_pop_blocking();
    uint32_t val = multicore_fifo_pop_blocking();
    if (out_val != NULL) {
        *out_val = val;
    }
    return (swd_status_t)st;
}

static swd_status_t ipc_mem_read32(uint32_t addr, uint32_t *out_val) {
    multicore_fifo_push_blocking(CMD_CORE1_MEM_READ32);
    multicore_fifo_push_blocking(addr);
    uint32_t st = multicore_fifo_pop_blocking();
    uint32_t val = multicore_fifo_pop_blocking();
    if (out_val != NULL) {
        *out_val = val;
    }
    return (swd_status_t)st;
}

static swd_status_t ipc_mem_write32(uint32_t addr, uint32_t val) {
    multicore_fifo_push_blocking(CMD_CORE1_MEM_WRITE32);
    multicore_fifo_push_blocking(addr);
    multicore_fifo_push_blocking(val);
    return (swd_status_t)multicore_fifo_pop_blocking();
}
static swd_status_t ipc_select_target(uint32_t target_id, uint32_t *out_dpidr) {
    multicore_fifo_push_blocking(CMD_CORE1_SELECT_TARGET);
    multicore_fifo_push_blocking(target_id);
    uint32_t st = multicore_fifo_pop_blocking();
    uint32_t dpidr = multicore_fifo_pop_blocking();
    if (out_dpidr != NULL) {
        *out_dpidr = dpidr;
    }
    return (swd_status_t)st;
}

static swd_status_t ipc_read_block(uint32_t bank, uint32_t addr, uint32_t word_count) {
    multicore_fifo_push_blocking(CMD_CORE1_READ_BLOCK);
    multicore_fifo_push_blocking(bank);
    multicore_fifo_push_blocking(addr);
    multicore_fifo_push_blocking(word_count);
    swd_status_t st = (swd_status_t)multicore_fifo_pop_blocking();
    __dmb();
    return st;
}

static swd_status_t halt_selected_core(uint32_t *out_dhcsr) {
    swd_status_t st =
        ipc_mem_write32(CORTEX_REG_DHCSR, DHCSR_DBGKEY | DHCSR_C_DEBUGEN | DHCSR_C_HALT);
    if (st != SWD_OK) {
        return st;
    }
    return ipc_mem_read32(CORTEX_REG_DHCSR, out_dhcsr);
}

static swd_status_t resume_selected_core(uint32_t *out_dhcsr) {
    swd_status_t st = ipc_mem_write32(CORTEX_REG_DHCSR, DHCSR_DBGKEY | DHCSR_C_DEBUGEN);
    if (st != SWD_OK) {
        return st;
    }
    st = ipc_mem_write32(CORTEX_REG_DHCSR, DHCSR_DBGKEY);
    if (st != SWD_OK) {
        return st;
    }
    return ipc_mem_read32(CORTEX_REG_DHCSR, out_dhcsr);
}
static swd_status_t ssi_xfer_bytes(uint8_t byte_val, int count) {
    for (int i = 0; i < count; i++) {
        swd_status_t st = ipc_mem_write32(RP2040_XIP_SSI_DR0, (uint32_t)byte_val);
        if (st != SWD_OK) {
            return st;
        }
    }

    uint32_t sr = 0;
    int tries = 0;
    for (; tries < 100; tries++) {
        swd_status_t st = ipc_mem_read32(RP2040_XIP_SSI_SR, &sr);
        if (st != SWD_OK) {
            return st;
        }
        if ((sr & RP2040_SSI_SR_BUSY) == 0U) {
            break;
        }
    }
    if (tries == 100) {
        return SWD_WAIT;
    }

    for (int i = 0; i < count; i++) {
        uint32_t dummy = 0;
        swd_status_t st = ipc_mem_read32(RP2040_XIP_SSI_DR0, &dummy);
        if (st != SWD_OK) {
            return st;
        }
    }
    return SWD_OK;
}

static swd_status_t xip_exit_continuous_read(void) {
    static const uint32_t sd_pads[4] = {RP2040_PADS_QSPI_SD0, RP2040_PADS_QSPI_SD1,
                                        RP2040_PADS_QSPI_SD2, RP2040_PADS_QSPI_SD3};
    uint32_t dummy = 0;
    swd_status_t st;

    if ((st = ipc_mem_write32(RP2040_XIP_SSI_SSIENR, 0U)) != SWD_OK ||
        (st = ipc_mem_read32(RP2040_XIP_SSI_SR, &dummy)) != SWD_OK ||
        (st = ipc_mem_read32(RP2040_XIP_SSI_ICR, &dummy)) != SWD_OK ||
        (st = ipc_mem_write32(RP2040_XIP_SSI_BAUDR, RP2040_SSI_BAUDR_EXIT)) != SWD_OK ||
        (st = ipc_mem_write32(RP2040_XIP_SSI_CTRLR0, RP2040_SSI_CTRLR0_SPI8)) != SWD_OK ||
        (st = ipc_mem_write32(RP2040_XIP_SSI_SER, 1U)) != SWD_OK ||
        (st = ipc_mem_write32(RP2040_XIP_SSI_SSIENR, 1U)) != SWD_OK) {
        return st;
    }

    uint32_t pad_save = 0;
    st = ipc_mem_read32(RP2040_PADS_QSPI_SD0, &pad_save);
    if (st != SWD_OK) {
        return st;
    }

    uint32_t pad_tmp =
        (pad_save & ~(RP2040_PADS_QSPI_OD | RP2040_PADS_QSPI_PUE | RP2040_PADS_QSPI_PDE)) |
        RP2040_PADS_QSPI_OD | RP2040_PADS_QSPI_PDE;

    st = ipc_mem_write32(RP2040_IO_QSPI_SS_CTRL, RP2040_IO_QSPI_SS_OUTOVER_HIGH);
    if (st != SWD_OK) {
        return st;
    }
    for (int i = 0; i < 4; i++) {
        st = ipc_mem_write32(sd_pads[i], pad_tmp);
        if (st != SWD_OK) {
            return st;
        }
    }
    busy_wait_us(100);
    st = ssi_xfer_bytes(0x00U, 4);
    if (st != SWD_OK) {
        return st;
    }

    pad_tmp = (pad_tmp & ~RP2040_PADS_QSPI_PDE) | RP2040_PADS_QSPI_PUE;
    for (int i = 0; i < 4; i++) {
        st = ipc_mem_write32(sd_pads[i], pad_tmp);
        if (st != SWD_OK) {
            return st;
        }
    }
    st = ipc_mem_write32(RP2040_IO_QSPI_SS_CTRL, RP2040_IO_QSPI_SS_OUTOVER_LOW);
    if (st != SWD_OK) {
        return st;
    }
    busy_wait_us(100);
    st = ssi_xfer_bytes(0x00U, 4);
    if (st != SWD_OK) {
        return st;
    }
    st = ipc_mem_write32(RP2040_IO_QSPI_SS_CTRL, RP2040_IO_QSPI_SS_OUTOVER_HIGH);
    if (st != SWD_OK) {
        return st;
    }

    uint32_t pad_wp_hold = (pad_save & ~RP2040_PADS_QSPI_PDE) | RP2040_PADS_QSPI_PUE;
    if ((st = ipc_mem_write32(RP2040_PADS_QSPI_SD0, pad_save)) != SWD_OK ||
        (st = ipc_mem_write32(RP2040_PADS_QSPI_SD1, pad_save)) != SWD_OK ||
        (st = ipc_mem_write32(RP2040_PADS_QSPI_SD2, pad_wp_hold)) != SWD_OK ||
        (st = ipc_mem_write32(RP2040_PADS_QSPI_SD3, pad_wp_hold)) != SWD_OK) {
        return st;
    }
    busy_wait_us(100);

    if ((st = ipc_mem_write32(RP2040_IO_QSPI_SS_CTRL, RP2040_IO_QSPI_SS_OUTOVER_LOW)) != SWD_OK ||
        (st = ssi_xfer_bytes(0xFFU, 2)) != SWD_OK ||
        (st = ipc_mem_write32(RP2040_IO_QSPI_SS_CTRL, RP2040_IO_QSPI_SS_OUTOVER_HIGH)) != SWD_OK) {
        return st;
    }

    if ((st = ipc_mem_write32(RP2040_IO_QSPI_SS_CTRL, RP2040_IO_QSPI_SS_OUTOVER_LOW)) != SWD_OK ||
        (st = ssi_xfer_bytes(RP2040_FLASH_CMD_WAKE, 1)) != SWD_OK ||
        (st = ipc_mem_write32(RP2040_IO_QSPI_SS_CTRL, RP2040_IO_QSPI_SS_OUTOVER_HIGH)) != SWD_OK) {
        return st;
    }
    busy_wait_us(100);

    return ipc_mem_write32(RP2040_IO_QSPI_SS_CTRL, RP2040_IO_QSPI_SS_OUTOVER_NORMAL);
}

static swd_status_t xip_ensure_ready(uint32_t *out_ssienr_before, uint32_t *out_ssienr_after) {
    uint32_t ssienr_before = 0;
    swd_status_t st = ipc_mem_read32(RP2040_XIP_SSI_SSIENR, &ssienr_before);
    if (st != SWD_OK) {
        return st;
    }

    uint32_t resets = 0;
    st = ipc_mem_read32(RP2040_RESETS_RESET, &resets);
    if (st != SWD_OK) {
        return st;
    }
    st = ipc_mem_write32(RP2040_RESETS_RESET, resets | RP2040_RESETS_QSPI_MASK);
    if (st != SWD_OK) {
        return st;
    }
    st = ipc_mem_write32(RP2040_RESETS_RESET, resets & ~RP2040_RESETS_QSPI_MASK);
    if (st != SWD_OK) {
        return st;
    }

    uint32_t done = 0;
    int tries = 0;
    for (; tries < 100; tries++) {
        st = ipc_mem_read32(RP2040_RESETS_RESET_DONE, &done);
        if (st != SWD_OK) {
            return st;
        }
        if ((done & RP2040_RESETS_QSPI_MASK) == RP2040_RESETS_QSPI_MASK) {
            break;
        }
    }
    if (tries == 100) {
        return SWD_WAIT;
    }

    static const uint32_t qspi_ctrls[6] = {RP2040_IO_QSPI_SCLK_CTRL, RP2040_IO_QSPI_SS_CTRL,
                                           RP2040_IO_QSPI_SD0_CTRL,  RP2040_IO_QSPI_SD1_CTRL,
                                           RP2040_IO_QSPI_SD2_CTRL,  RP2040_IO_QSPI_SD3_CTRL};
    for (int i = 0; i < 6; i++) {
        st = ipc_mem_write32(qspi_ctrls[i], RP2040_IO_QSPI_FUNC_XIP);
        if (st != SWD_OK) {
            return st;
        }
    }

    st = xip_exit_continuous_read();
    if (st != SWD_OK) {
        return st;
    }

    if ((st = ipc_mem_write32(RP2040_XIP_SSI_SSIENR, 0U)) != SWD_OK ||
        (st = ipc_mem_write32(RP2040_XIP_SSI_CTRLR0, RP2040_SSI_CTRLR0_STD32)) != SWD_OK ||
        (st = ipc_mem_write32(RP2040_XIP_SSI_CTRLR1, 0U)) != SWD_OK ||
        (st = ipc_mem_write32(RP2040_XIP_SSI_BAUDR, RP2040_SSI_BAUDR_SAFE)) != SWD_OK ||
        (st = ipc_mem_write32(RP2040_XIP_SSI_SER, 1U)) != SWD_OK ||
        (st = ipc_mem_write32(RP2040_XIP_SSI_SPI_CTRLR0, RP2040_SSI_SPI_CTRLR0_03)) != SWD_OK ||
        (st = ipc_mem_write32(RP2040_XIP_SSI_SSIENR, 1U)) != SWD_OK) {
        return st;
    }

    uint32_t ssienr_after = 0;
    st = ipc_mem_read32(RP2040_XIP_SSI_SSIENR, &ssienr_after);
    if (st != SWD_OK) {
        return st;
    }

    if ((st = ipc_mem_write32(RP2040_XIP_CTRL_CTRL, RP2040_XIP_CTRL_DEFAULT)) != SWD_OK ||
        (st = ipc_mem_write32(RP2040_XIP_CTRL_FLUSH, 1U)) != SWD_OK) {
        return st;
    }
    uint32_t flush_done = 0;
    st = ipc_mem_read32(RP2040_XIP_CTRL_FLUSH, &flush_done);
    if (st != SWD_OK) {
        return st;
    }

    if (out_ssienr_before != NULL) {
        *out_ssienr_before = ssienr_before;
    }
    if (out_ssienr_after != NULL) {
        *out_ssienr_after = ssienr_after;
    }
    return SWD_OK;
}
void fsm_run() {
    char msg[64] = {0};
    char id_str[32] = {0};
    switch (current_state) {
    case BOOT:
        if (watchdog_caused_reboot()) {
            current_state = WATCHDOG_RESET;
        } else {
            current_state = PLATFORM_INIT;
        }
        break;

    case PLATFORM_INIT:
        printf("PLATFORM_INIT\n");
        board_init();
        transport_usb_init();

        static bool core1_checked = false;
        if (!core1_checked) {
            uint32_t pong = ipc_cmd_simple(CMD_CORE1_PING);
            if (pong == RESP_CORE1_PONG) {
                transport_send_event((const uint8_t *)"DBG:CORE1_OK\r\n", 14);
            } else {
                transport_send_event((const uint8_t *)"DBG:CORE1_FAIL\r\n", 16);
                current_state = ERROR;
                break;
            }
            core1_checked = true;
        }

        target_ctrl_init();

        if (!is_lcd_ready) {
            lcd_bus_init();
            lcd_init();
            is_lcd_ready = true;

            lcd_set_state(LCD_ICON_CHIP " DOLOS v0.4");
            lcd_set_error("BOOTING PROBE...");
        }

        if (!platform_init()) {
            lcd_set_state(LCD_ICON_ALERT " CRITICAL ERR");
            lcd_set_error("PLATFORM FAIL");
            current_state = ERROR;
            break;
        }

        static absolute_time_t timeout = {0};
        if (to_us_since_boot(timeout) == 0) {
            timeout = make_timeout_time_ms(1500);
        }

        if (get_absolute_time() < timeout) {
            break;
        }

        timeout = nil_time;
        target_reset_high();
        current_state = IDLE;
        break;

    case IDLE:
        lcd_set_state(LCD_ICON_LINK " DOLOS READY");
        lcd_set_error("AWAITING HOST...");
        transport_command_t cmd = transport_process_command();
        if (cmd == CMD_START_SESSION) {
            current_state = RESCUE_RESET;
        }
        break;

    case RESCUE_RESET: {
        lcd_set_state(LCD_ICON_CHIP " RESCUE DP");
        lcd_set_error("PSM RESET...");

        uint32_t rescue_dpidr = 0;
        swd_status_t st = ipc_cmd_u32(CMD_CORE1_RESCUE_RESET, &rescue_dpidr);

        snprintf(msg, sizeof(msg), "DBG:RESCUE st=%u DPIDR=0x%08X\r\n", (unsigned int)st,
                 (unsigned int)rescue_dpidr);
        transport_send_event((const uint8_t *)msg, strlen(msg));

        if (st != SWD_OK) {
            transport_send_event((const uint8_t *)"DBG:RESCUE_FAIL\r\n", 17);
            lcd_set_state(LCD_ICON_ALERT " RESCUE ERR");
            lcd_set_error("DP RESET FAIL");
            current_state = ERROR;
        } else {
            transport_send_event((const uint8_t *)"DBG:RESCUE_OK\r\n", 15);
            busy_wait_us(1000);
            current_state = ENTER_SWD;
        }
        break;
    }

    case ENTER_SWD:
        lcd_set_state(LCD_ICON_LINK " SWD v2 WAKE");
        lcd_set_error("DORMANT -> SWD");

        transport_send_event((const uint8_t *)"DBG:ENTER_SWD\r\n", 15);

        uint32_t resp = ipc_cmd_simple(CMD_CORE1_ENTER_SWD);

        if (resp != RESP_CORE1_OK) {
            lcd_set_state(LCD_ICON_ALERT " FIFO FAULT");
            lcd_set_error("SYNC ERROR");
            current_state = ERROR;
            break;
        }

        transport_send_event((const uint8_t *)"DBG:SWD_MODE\r\n", 14);
        current_state = READ_IDCODE;
        break;

    case READ_IDCODE:
        lcd_set_state(LCD_ICON_LINK " DPIDR READ");
        lcd_set_error("REQ CORE ID...");

        uint32_t idcode = ipc_cmd_simple(CMD_CORE1_READ_IDCODE);
        snprintf(msg, sizeof(msg), "DBG:IDCODE=0x%08X\r\n", (unsigned int)idcode);
        snprintf(id_str, sizeof(id_str), "ID: 0x%08X", (unsigned int)idcode);

        transport_send_event((const uint8_t *)msg, strlen(msg));
        if (idcode != 0x0BC12477) {
            transport_send_event((const uint8_t *)"DBG:IDCODE_FAIL\r\n", 17);
            lcd_set_state(LCD_ICON_ALERT " SWD FAULT");
            lcd_set_error(id_str);
            current_state = ERROR;
        } else {
            transport_send_event((const uint8_t *)"DBG:IDCODE_OK\r\n", 15);
            lcd_set_state(LCD_ICON_OK " DPIDR VALID");
            lcd_set_error(id_str);
            lcd_hold_ms(DOLOS_LCD_DEMO_HOLD_MS);
            current_state = DP_POWER_UP;
        }
        break;

    case DP_POWER_UP: {
        lcd_set_state(LCD_ICON_BOLT " DAP POWER UP");
        lcd_set_error("REQ CTRL/STAT...");

        uint32_t ctrl_stat = 0;
        swd_status_t st = ipc_cmd_u32(CMD_CORE1_DP_POWER_UP, &ctrl_stat);

        snprintf(msg, sizeof(msg), "DBG:DP_PWR st=%u CTRL_STAT=0x%08X\r\n", (unsigned int)st,
                 (unsigned int)ctrl_stat);
        transport_send_event((const uint8_t *)msg, strlen(msg));

        if (st != SWD_OK) {
            transport_send_event((const uint8_t *)"DBG:DP_PWR_FAIL\r\n", 17);
            lcd_set_state(LCD_ICON_ALERT " DAP PWR ERR");
            lcd_set_error("CTRL/STAT FAIL");
            current_state = ERROR;
        } else {
            transport_send_event((const uint8_t *)"DBG:DP_PWR_OK\r\n", 15);
            snprintf(id_str, sizeof(id_str), "STAT: 0x%08X", (unsigned int)ctrl_stat);
            lcd_set_state(LCD_ICON_BOLT " DAP POWER ON");
            lcd_set_error(id_str);
            lcd_hold_ms(DOLOS_LCD_DEMO_HOLD_MS);
            current_state = MEM_PROBE;
        }
        break;
    }

    case MEM_PROBE: {
        lcd_set_state(LCD_ICON_CHIP " MEM-AP PROBE");
        lcd_set_error("READ IDR/CPUID..");

        uint32_t ap_idr = 0;
        swd_status_t st_idr = ipc_cmd_u32(CMD_CORE1_MEM_INIT, &ap_idr);

        snprintf(msg, sizeof(msg), "DBG:AP_IDR st=%u IDR=0x%08X\r\n", (unsigned int)st_idr,
                 (unsigned int)ap_idr);
        transport_send_event((const uint8_t *)msg, strlen(msg));

        if (st_idr != SWD_OK) {
            transport_send_event((const uint8_t *)"DBG:MEM_FAIL\r\n", 14);
            lcd_set_state(LCD_ICON_ALERT " MEM-AP ERR");
            lcd_set_error("IDR/CSW FAIL");
            current_state = ERROR;
            break;
        }

        uint32_t cpuid = 0;
        swd_status_t st_cpu = ipc_mem_read32(0xE000ED00U, &cpuid);

        uint32_t rom_magic = 0;
        swd_status_t st_rom = ipc_mem_read32(0x00000010U, &rom_magic);

        snprintf(msg, sizeof(msg), "DBG:CPUID st=%u VAL=0x%08X\r\n", (unsigned int)st_cpu,
                 (unsigned int)cpuid);
        transport_send_event((const uint8_t *)msg, strlen(msg));

        snprintf(msg, sizeof(msg), "DBG:BOOTROM st=%u VAL=0x%08X\r\n", (unsigned int)st_rom,
                 (unsigned int)rom_magic);
        transport_send_event((const uint8_t *)msg, strlen(msg));

        uint32_t chip_reset = 0;
        swd_status_t st_chip_rst = ipc_mem_read32(RP2040_CHIP_RESET, &chip_reset);
        unsigned int had_psm = ((chip_reset & RP2040_CHIP_RESET_HAD_PSM_RESTART) != 0U) ? 1U : 0U;

        snprintf(msg, sizeof(msg), "DBG:CHIP_RESET st=%u VAL=0x%08X HAD_PSM_RESTART=%u\r\n",
                 (unsigned int)st_chip_rst, (unsigned int)chip_reset, had_psm);
        transport_send_event((const uint8_t *)msg, strlen(msg));

        if (st_cpu != SWD_OK || st_rom != SWD_OK || st_chip_rst != SWD_OK) {
            transport_send_event((const uint8_t *)"DBG:MEM_FAIL\r\n", 14);
            lcd_set_state(LCD_ICON_ALERT " AHB READ ERR");
            lcd_set_error("MEM ACCESS ERR");
            current_state = ERROR;
        } else {
            transport_send_event((const uint8_t *)"DBG:MEM_OK\r\n", 12);
            snprintf(id_str, sizeof(id_str), "CPU: 0x%08X", (unsigned int)cpuid);
            lcd_set_state(LCD_ICON_CHIP " AHB-AP READY");
            lcd_set_error(id_str);
            lcd_hold_ms(DOLOS_LCD_DEMO_HOLD_MS);
            current_state = HALT_CORE;
        }
        break;
    }

    case HALT_CORE: {
        lcd_set_state(LCD_ICON_LOCK " HALT DUAL-CORE");
        lcd_set_error("FREEZING C1/C0..");

        uint32_t dhcsr_c1 = 0;
        swd_status_t st_sel1 = ipc_select_target(CORE1_INSTANCE_ID, NULL);
        uint32_t dlpidr_c1 = 0;
        swd_status_t st_dl1 =
            (st_sel1 == SWD_OK) ? ipc_cmd_u32(CMD_CORE1_READ_DLPIDR, &dlpidr_c1) : st_sel1;

        snprintf(msg, sizeof(msg), "DBG:DLPIDR_C1 st=%u VAL=0x%08X\r\n", (unsigned int)st_dl1,
                 (unsigned int)dlpidr_c1);
        transport_send_event((const uint8_t *)msg, strlen(msg));

        if (st_dl1 != SWD_OK || dlpidr_c1 != 0x10000001U) {
            transport_send_event((const uint8_t *)"DBG:HALT_FAIL\r\n", 15);
            lcd_set_state(LCD_ICON_ALERT " C1 DLPIDR ERR");
            lcd_set_error("WRONG INSTANCE");
            current_state = ERROR;
            break;
        }
        swd_status_t st_h1 = (st_sel1 == SWD_OK) ? halt_selected_core(&dhcsr_c1) : st_sel1;

        snprintf(msg, sizeof(msg), "DBG:HALT_C1 st=%u/%u DHCSR=0x%08X\r\n", (unsigned int)st_sel1,
                 (unsigned int)st_h1, (unsigned int)dhcsr_c1);
        transport_send_event((const uint8_t *)msg, strlen(msg));

        if (st_sel1 != SWD_OK || st_h1 != SWD_OK || (dhcsr_c1 & DHCSR_S_HALT) == 0) {
            transport_send_event((const uint8_t *)"DBG:HALT_FAIL\r\n", 15);
            lcd_set_state(LCD_ICON_ALERT " C1 HALT ERR");
            lcd_set_error("CORE1 S_HALT=0");
            current_state = ERROR;
            break;
        }

        uint32_t dhcsr_c0 = 0;
        swd_status_t st_sel0 = ipc_select_target(CORE0_INSTANCE_ID, NULL);

        uint32_t dlpidr_c0 = 0;
        swd_status_t st_dl0 =
            (st_sel0 == SWD_OK) ? ipc_cmd_u32(CMD_CORE1_READ_DLPIDR, &dlpidr_c0) : st_sel0;

        snprintf(msg, sizeof(msg), "DBG:DLPIDR_C0 st=%u VAL=0x%08X\r\n", (unsigned int)st_dl0,
                 (unsigned int)dlpidr_c0);
        transport_send_event((const uint8_t *)msg, strlen(msg));

        if (st_dl0 != SWD_OK || dlpidr_c0 != 0x00000001U) {
            transport_send_event((const uint8_t *)"DBG:HALT_FAIL\r\n", 15);
            lcd_set_state(LCD_ICON_ALERT " C0 DLPIDR ERR");
            lcd_set_error("WRONG INSTANCE");
            current_state = ERROR;
            break;
        }

        swd_status_t st_h0 = (st_sel0 == SWD_OK) ? halt_selected_core(&dhcsr_c0) : st_sel0;

        snprintf(msg, sizeof(msg), "DBG:HALT_C0 st=%u/%u DHCSR=0x%08X\r\n", (unsigned int)st_sel0,
                 (unsigned int)st_h0, (unsigned int)dhcsr_c0);
        transport_send_event((const uint8_t *)msg, strlen(msg));

        if (st_sel0 != SWD_OK || st_h0 != SWD_OK || (dhcsr_c0 & DHCSR_S_HALT) == 0) {
            transport_send_event((const uint8_t *)"DBG:HALT_FAIL\r\n", 15);
            lcd_set_state(LCD_ICON_ALERT " C0 HALT ERR");
            lcd_set_error("CORE0 S_HALT=0");
            current_state = ERROR;
            break;
        }

        transport_send_event((const uint8_t *)"DBG:HALT_OK\r\n", 13);
        lcd_set_state(LCD_ICON_LOCK " DUAL HALT OK");
        lcd_set_error("C0+C1 S_HALT=1");
        lcd_hold_ms(DOLOS_LCD_DEMO_HOLD_MS);
        current_state = XIP_PROBE;
        break;
    }

    case XIP_PROBE: {
        lcd_set_state(LCD_ICON_CHIP " XIP FLASH CHK");
        lcd_set_error("PROBING SSI...");

        uint32_t ssienr_before = 0;
        uint32_t ssienr = 0;
        swd_status_t st_xip = xip_ensure_ready(&ssienr_before, &ssienr);

        snprintf(msg, sizeof(msg), "DBG:XIP_SSI mode=FORCED prev=%u ssienr=0x%08X st=%u\r\n",
                 (unsigned int)(ssienr_before & 1U), (unsigned int)ssienr, (unsigned int)st_xip);
        transport_send_event((const uint8_t *)msg, strlen(msg));

        if (st_xip != SWD_OK || (ssienr & 1U) == 0U) {
            transport_send_event((const uint8_t *)"DBG:XIP_FAIL\r\n", 14);
            lcd_set_state(LCD_ICON_ALERT " XIP SSI ERR");
            lcd_set_error("SSIENR = 0");
            current_state = ERROR;
            break;
        }

        uint32_t boot2_w0 = 0;
        uint32_t boot2_crc = 0;
        uint32_t app_msp = 0;
        uint32_t app_rst = 0;

        swd_status_t st_b0 = ipc_mem_read32(RP2040_FLASH_NOCACHE_BASE, &boot2_w0);
        swd_status_t st_bc = ipc_mem_read32(RP2040_FLASH_NOCACHE_BOOT2_CRC, &boot2_crc);
        swd_status_t st_sp = ipc_mem_read32(RP2040_FLASH_NOCACHE_VTOR_MSP, &app_msp);
        swd_status_t st_rs = ipc_mem_read32(RP2040_FLASH_NOCACHE_VTOR_RESET, &app_rst);
        snprintf(msg, sizeof(msg), "DBG:FLASH_BOOT2 w0=0x%08X crc=0x%08X\r\n",
                 (unsigned int)boot2_w0, (unsigned int)boot2_crc);
        transport_send_event((const uint8_t *)msg, strlen(msg));

        snprintf(msg, sizeof(msg), "DBG:FLASH_VTOR msp=0x%08X rst=0x%08X\r\n",
                 (unsigned int)app_msp, (unsigned int)app_rst);
        transport_send_event((const uint8_t *)msg, strlen(msg));

        bool boot2_ok = (boot2_w0 != 0x00000000U && boot2_w0 != 0xFFFFFFFFU &&
                         boot2_crc != 0x00000000U && boot2_crc != 0xFFFFFFFFU);
        bool msp_ok = (app_msp >= RP2040_SRAM_BASE && app_msp <= RP2040_SRAM_END);
        bool rst_ok = (app_rst >= RP2040_FLASH_VTOR_MSP && app_rst < RP2040_FLASH_END &&
                       (app_rst & 1U) == 1U);

        if (st_b0 != SWD_OK || st_bc != SWD_OK || st_sp != SWD_OK || st_rs != SWD_OK) {
            transport_send_event((const uint8_t *)"DBG:XIP_FAIL\r\n", 14);
            lcd_set_state(LCD_ICON_ALERT " FLASH ERR");
            lcd_set_error("SWD READ ERR");
            current_state = ERROR;
            break;
        }

        if (!boot2_ok || !msp_ok || !rst_ok) {
            snprintf(msg, sizeof(msg), "DBG:FLASH_WARN boot2=%u msp=%u rst=%u\r\n",
                     boot2_ok ? 1U : 0U, msp_ok ? 1U : 0U, rst_ok ? 1U : 0U);
            transport_send_event((const uint8_t *)msg, strlen(msg));
        }

        transport_send_event((const uint8_t *)"DBG:XIP_OK\r\n", 12);
        absolute_time_t blk_t0 = get_absolute_time();
        swd_status_t st_blk = ipc_read_block(0U, RP2040_FLASH_NOCACHE_BASE, DOLOS_BLOCK_WORDS);
        int64_t blk_us = absolute_time_diff_us(blk_t0, get_absolute_time());

        bool match_ok = (st_blk == SWD_OK) && (dolos_dump_buf[0][0] == boot2_w0) &&
                        (dolos_dump_buf[0][63] == boot2_crc) &&
                        (dolos_dump_buf[0][64] == app_msp) && (dolos_dump_buf[0][65] == app_rst);

        snprintf(msg, sizeof(msg), "DBG:BLK1K st=%u us=%u match=%u\r\n", (unsigned int)st_blk,
                 (unsigned int)blk_us, match_ok ? 1U : 0U);
        transport_send_event((const uint8_t *)msg, strlen(msg));

        if (!match_ok) {
            transport_send_event((const uint8_t *)"DBG:BLK1K_FAIL\r\n", 16);
            lcd_set_state(LCD_ICON_ALERT " BLK 1KB ERR");
            lcd_set_error("MISMATCH/FAULT");
            current_state = ERROR;
            break;
        }

        transport_send_event((const uint8_t *)"DBG:BLK1K_OK\r\n", 14);
        snprintf(id_str, sizeof(id_str), "SP: 0x%08X", (unsigned int)app_msp);
        lcd_set_state(LCD_ICON_OK " FLASH READY");
        lcd_set_error(id_str);
        lcd_hold_ms(IDCODE_DISPLAY_HOLD_MS);
        current_state = RESUME_CORE;
        break;
    }

    case RESUME_CORE: {
        uint32_t dhcsr_r1 = 0;
        swd_status_t st_rs1 = ipc_select_target(CORE1_INSTANCE_ID, NULL);
        swd_status_t st_r1 = (st_rs1 == SWD_OK) ? resume_selected_core(&dhcsr_r1) : st_rs1;

        snprintf(msg, sizeof(msg), "DBG:RESUME_C1 st=%u/%u DHCSR=0x%08X\r\n", (unsigned int)st_rs1,
                 (unsigned int)st_r1, (unsigned int)dhcsr_r1);
        transport_send_event((const uint8_t *)msg, strlen(msg));

        uint32_t dhcsr_r0 = 0;
        swd_status_t st_rs0 = ipc_select_target(CORE0_INSTANCE_ID, NULL);
        swd_status_t st_r0 = (st_rs0 == SWD_OK) ? resume_selected_core(&dhcsr_r0) : st_rs0;

        snprintf(msg, sizeof(msg), "DBG:RESUME_C0 st=%u/%u DHCSR=0x%08X\r\n", (unsigned int)st_rs0,
                 (unsigned int)st_r0, (unsigned int)dhcsr_r0);
        transport_send_event((const uint8_t *)msg, strlen(msg));

        if (st_rs1 != SWD_OK || st_r1 != SWD_OK || (dhcsr_r1 & DHCSR_S_HALT) != 0 ||
            st_rs0 != SWD_OK || st_r0 != SWD_OK || (dhcsr_r0 & DHCSR_S_HALT) != 0) {
            transport_send_event((const uint8_t *)"DBG:RESUME_FAIL\r\n", 17);
            lcd_set_state(LCD_ICON_ALERT " RESUME ERR");
            lcd_set_error("STILL HALTED");
            current_state = ERROR;
            break;
        }

        transport_send_event((const uint8_t *)"DBG:RESUME_OK\r\n", 15);
        lcd_set_state(LCD_ICON_OK " DUAL RESUMED");
        lcd_set_error("SESSION COMPLETE");
        lcd_hold_ms(DOLOS_LCD_DEMO_HOLD_MS);
        current_state = IDLE;
        break;
    }

    case ERROR:
        printf("Estado: ERROR\n");

        lcd_set_state(LCD_ICON_ALERT "    ERROR    " LCD_ICON_ALERT);
        lcd_set_error("BUS UNRESPONSIVE");
        lcd_hold_ms(3000);

        bool tela_acesa = true;
        while (1) {
            tela_acesa = !tela_acesa;

            if (tela_acesa) {
                lcd_set_state(LCD_ICON_ALERT " SYSTEM HALT " LCD_ICON_ALERT);
                lcd_set_error("BUS UNRESPONSIVE");
            } else {
                lcd_set_state("");
            }

            lcd_hold_ms(500);
        }

    case WATCHDOG_RESET:
        lcd_set_state(LCD_ICON_ALERT " WATCHDOG RST");
        lcd_set_error("RECOVERING...");
        transport_set_watchdog_flag();
        current_state = PLATFORM_INIT;
        break;
    }
}
