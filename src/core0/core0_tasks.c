#include "core0/core0_tasks.h"
#include "app/app.h"
#include "bsp/board.h"
#include "display/lcd.h"
#include "hardware/watchdog.h"
#include "opcodes/ipc_opcodes.h"
#include "pico/multicore.h"
#include "pico/stdlib.h"
#include "platform/platform_init.h"
#include "swd/swd_phy.h"
#include "swd/swd_proto.h"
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
    TARGET_HOLD_RESET,
    ENTER_SWD,
    READ_IDCODE,
    DP_POWER_UP,
    MEM_PROBE,
    HALT_CORE,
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
            current_state = TARGET_HOLD_RESET;
        }
        break;

    case TARGET_HOLD_RESET:
        lcd_set_state(LCD_ICON_CHIP " TARGET RESET");
        lcd_set_error("PULSE RUN LOW...");

        target_reset_low();
        sleep_ms(10);

        target_reset_high();
        busy_wait_us(1000);

        current_state = ENTER_SWD;
        break;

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

        if (st_cpu != SWD_OK || st_rom != SWD_OK) {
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
        lcd_set_state(LCD_ICON_LOCK " HALTING CORE0");
        lcd_set_error("WR DHCSR...");

        swd_status_t st_wr =
            ipc_mem_write32(CORTEX_REG_DHCSR, DHCSR_DBGKEY | DHCSR_C_DEBUGEN | DHCSR_C_HALT);

        uint32_t dhcsr = 0;
        swd_status_t st_rd = ipc_mem_read32(CORTEX_REG_DHCSR, &dhcsr);

        snprintf(msg, sizeof(msg), "DBG:HALT st_w=%u st_r=%u DHCSR=0x%08X\r\n", (unsigned int)st_wr,
                 (unsigned int)st_rd, (unsigned int)dhcsr);
        transport_send_event((const uint8_t *)msg, strlen(msg));

        if (st_wr != SWD_OK || st_rd != SWD_OK || (dhcsr & DHCSR_S_HALT) == 0) {
            transport_send_event((const uint8_t *)"DBG:HALT_FAIL\r\n", 15);
            lcd_set_state(LCD_ICON_ALERT " HALT FAULT");
            lcd_set_error("S_HALT = 0");
            current_state = ERROR;
            break;
        }

        transport_send_event((const uint8_t *)"DBG:HALT_OK\r\n", 13);
        snprintf(id_str, sizeof(id_str), "DH: 0x%08X", (unsigned int)dhcsr);
        lcd_set_state(LCD_ICON_LOCK " CORE0 HALTED");
        lcd_set_error(id_str);
        lcd_hold_ms(IDCODE_DISPLAY_HOLD_MS);

        swd_status_t st_res = ipc_mem_write32(CORTEX_REG_DHCSR, DHCSR_DBGKEY | DHCSR_C_DEBUGEN);
        swd_status_t st_clr = ipc_mem_write32(CORTEX_REG_DHCSR, DHCSR_DBGKEY);

        uint32_t dhcsr_res = 0;
        swd_status_t st_res_rd = ipc_mem_read32(CORTEX_REG_DHCSR, &dhcsr_res);

        snprintf(msg, sizeof(msg), "DBG:RESUME st=%u/%u/%u DHCSR=0x%08X\r\n", (unsigned int)st_res,
                 (unsigned int)st_clr, (unsigned int)st_res_rd, (unsigned int)dhcsr_res);
        transport_send_event((const uint8_t *)msg, strlen(msg));

        if (st_res != SWD_OK || st_clr != SWD_OK || st_res_rd != SWD_OK ||
            (dhcsr_res & DHCSR_S_HALT) != 0) {
            transport_send_event((const uint8_t *)"DBG:RESUME_FAIL\r\n", 17);
            lcd_set_state(LCD_ICON_ALERT " RESUME ERR");
            lcd_set_error("STILL HALTED");
            current_state = ERROR;
            break;
        }

        transport_send_event((const uint8_t *)"DBG:RESUME_OK\r\n", 15);
        lcd_set_state(LCD_ICON_OK " CORE0 RESUMED");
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

    default:
        break;
    }
}