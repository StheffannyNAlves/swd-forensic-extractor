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
            multicore_fifo_push_blocking(CMD_CORE1_PING);
            uint32_t pong = multicore_fifo_pop_blocking();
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

            lcd_set_state("SWD PROBE v1.0");
            lcd_set_error("SYS: BOOTING...");
        }

        if (!platform_init()) {
            lcd_set_state("CRITICAL ERROR");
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
        lcd_set_state("[ IDLE STATE ]  ");
        lcd_set_error("AWAITING HOST...");
        transport_command_t cmd = transport_process_command();
        if (cmd == CMD_START_SESSION) {
            current_state = TARGET_HOLD_RESET;
        }
        break;

    case TARGET_HOLD_RESET:
        lcd_set_state("[ TARGET RST ]");
        lcd_set_error("ASSERTING LOW...");

        target_reset_low();
        sleep_ms(10);

        target_reset_high();
        busy_wait_us(1000);

        current_state = ENTER_SWD;
        break;

    case ENTER_SWD:
        lcd_set_state("[ LINK CONFIG ]");
        lcd_set_error("TX: SWDv2 WAKE");

        transport_send_event((const uint8_t *)"DBG:ENTER_SWD\r\n", 15);

        multicore_fifo_push_blocking(CMD_CORE1_ENTER_SWD);
        uint32_t resp = multicore_fifo_pop_blocking();

        if (resp != RESP_CORE1_OK) {
            lcd_set_state("FIFO FAULT");
            lcd_set_error("SYNC ERROR");
            current_state = ERROR;
            break;
        }

        transport_send_event((const uint8_t *)"DBG:SWD_MODE\r\n", 14);
        current_state = READ_IDCODE;
        break;

    case READ_IDCODE:
        lcd_set_state("DPIDR READ");
        lcd_set_error("REQ CORE ID...");

        multicore_fifo_push_blocking(CMD_CORE1_READ_IDCODE);

        uint32_t idcode = multicore_fifo_pop_blocking();
        snprintf(msg, sizeof(msg), "DBG:IDCODE=0x%08X\r\n", (unsigned int)idcode);
        snprintf(id_str, sizeof(id_str), "ID: 0x%08X", (unsigned int)idcode);

        transport_send_event((const uint8_t *)msg, strlen(msg));
        if (idcode != 0x0BC12477) {
            transport_send_event((const uint8_t *)"DBG:IDCODE_FAIL\r\n", 17);
            lcd_set_state("SWD FAULT");
            lcd_set_error(id_str);
            current_state = ERROR;
        } else {
            transport_send_event((const uint8_t *)"DBG:IDCODE_OK\r\n", 15);
            lcd_set_state("IDCODE OK");
            lcd_set_error(id_str);
            current_state = DP_POWER_UP;
        }
        break;

    case DP_POWER_UP: {
        lcd_set_state("DAP POWER UP");
        lcd_set_error("REQ CTRL/STAT...");

        multicore_fifo_push_blocking(CMD_CORE1_DP_POWER_UP);
        uint32_t st = multicore_fifo_pop_blocking();
        uint32_t ctrl_stat = multicore_fifo_pop_blocking();

        snprintf(msg, sizeof(msg), "DBG:DP_PWR st=%u CTRL_STAT=0x%08X\r\n", (unsigned int)st,
                 (unsigned int)ctrl_stat);
        transport_send_event((const uint8_t *)msg, strlen(msg));

        if (st != SWD_OK) {
            transport_send_event((const uint8_t *)"DBG:DP_PWR_FAIL\r\n", 17);
            lcd_set_state("DAP PWR FAULT");
            lcd_set_error("CTRL/STAT FAIL");
            current_state = ERROR;
        } else {
            transport_send_event((const uint8_t *)"DBG:DP_PWR_OK\r\n", 15);
            current_state = MEM_PROBE;
        }
        break;
    }

    case MEM_PROBE: {
        lcd_set_state("MEM-AP PROBE");
        lcd_set_error("READ IDR/CPUID..");

        multicore_fifo_push_blocking(CMD_CORE1_MEM_INIT);
        uint32_t st_idr = multicore_fifo_pop_blocking();
        uint32_t ap_idr = multicore_fifo_pop_blocking();

        snprintf(msg, sizeof(msg), "DBG:AP_IDR st=%u IDR=0x%08X\r\n", (unsigned int)st_idr,
                 (unsigned int)ap_idr);
        transport_send_event((const uint8_t *)msg, strlen(msg));

        if (st_idr != SWD_OK) {
            transport_send_event((const uint8_t *)"DBG:MEM_FAIL\r\n", 14);
            lcd_set_state("MEM-AP FAULT");
            lcd_set_error("IDR/CSW FAIL");
            current_state = ERROR;
            break;
        }

        multicore_fifo_push_blocking(CMD_CORE1_MEM_READ32);
        multicore_fifo_push_blocking(0xE000ED00U);
        uint32_t st_cpu = multicore_fifo_pop_blocking();
        uint32_t cpuid = multicore_fifo_pop_blocking();

        multicore_fifo_push_blocking(CMD_CORE1_MEM_READ32);
        multicore_fifo_push_blocking(0x00000010U);
        uint32_t st_rom = multicore_fifo_pop_blocking();
        uint32_t rom_magic = multicore_fifo_pop_blocking();

        snprintf(msg, sizeof(msg), "DBG:CPUID st=%u VAL=0x%08X\r\n", (unsigned int)st_cpu,
                 (unsigned int)cpuid);
        transport_send_event((const uint8_t *)msg, strlen(msg));

        snprintf(msg, sizeof(msg), "DBG:BOOTROM st=%u VAL=0x%08X\r\n", (unsigned int)st_rom,
                 (unsigned int)rom_magic);
        transport_send_event((const uint8_t *)msg, strlen(msg));

        if (st_cpu != SWD_OK || st_rom != SWD_OK) {
            transport_send_event((const uint8_t *)"DBG:MEM_FAIL\r\n", 14);
            lcd_set_state("MEM READ FAULT");
            lcd_set_error("AHB ACCESS ERR");
            current_state = ERROR;

        } else {
            transport_send_event((const uint8_t *)"DBG:MEM_OK\r\n", 12);
            current_state = HALT_CORE;
        }
        break;
    }

    case HALT_CORE: {
        lcd_set_state("HALTING CORE0");
        lcd_set_error("WR DHCSR...");

        multicore_fifo_push_blocking(CMD_CORE1_MEM_WRITE32);
        multicore_fifo_push_blocking(CORTEX_REG_DHCSR);
        multicore_fifo_push_blocking(DHCSR_DBGKEY | DHCSR_C_DEBUGEN | DHCSR_C_HALT);
        uint32_t st_wr = multicore_fifo_pop_blocking();

        multicore_fifo_push_blocking(CMD_CORE1_MEM_READ32);
        multicore_fifo_push_blocking(CORTEX_REG_DHCSR);
        uint32_t st_rd = multicore_fifo_pop_blocking();
        uint32_t dhcsr = multicore_fifo_pop_blocking();

        snprintf(msg, sizeof(msg), "DBG:HALT st_w=%u st_r=%u DHCSR=0x%08X\r\n", (unsigned int)st_wr,
                 (unsigned int)st_rd, (unsigned int)dhcsr);
        transport_send_event((const uint8_t *)msg, strlen(msg));

        if (st_wr != SWD_OK || st_rd != SWD_OK || (dhcsr & DHCSR_S_HALT) == 0) {
            transport_send_event((const uint8_t *)"DBG:HALT_FAIL\r\n", 15);
            lcd_set_state("HALT FAULT");
            lcd_set_error("S_HALT = 0");
            current_state = ERROR;
            break;
        }

        transport_send_event((const uint8_t *)"DBG:HALT_OK\r\n", 13);
        snprintf(id_str, sizeof(id_str), "DH: 0x%08X", (unsigned int)dhcsr);
        lcd_set_state("CORE0 HALTED");
        lcd_set_error(id_str);

        for (int i = 0; i < IDCODE_DISPLAY_HOLD_MS; i += 10) {
            transport_usb_task();
            sleep_ms(10);
        }

        multicore_fifo_push_blocking(CMD_CORE1_MEM_WRITE32);
        multicore_fifo_push_blocking(CORTEX_REG_DHCSR);
        multicore_fifo_push_blocking(DHCSR_DBGKEY | DHCSR_C_DEBUGEN);
        uint32_t st_res = multicore_fifo_pop_blocking();

        multicore_fifo_push_blocking(CMD_CORE1_MEM_WRITE32);
        multicore_fifo_push_blocking(CORTEX_REG_DHCSR);
        multicore_fifo_push_blocking(DHCSR_DBGKEY);
        uint32_t st_clr = multicore_fifo_pop_blocking();

        multicore_fifo_push_blocking(CMD_CORE1_MEM_READ32);
        multicore_fifo_push_blocking(CORTEX_REG_DHCSR);
        uint32_t st_res_rd = multicore_fifo_pop_blocking();
        uint32_t dhcsr_res = multicore_fifo_pop_blocking();

        snprintf(msg, sizeof(msg), "DBG:RESUME st=%u/%u/%u DHCSR=0x%08X\r\n", (unsigned int)st_res,
                 (unsigned int)st_clr, (unsigned int)st_res_rd, (unsigned int)dhcsr_res);
        transport_send_event((const uint8_t *)msg, strlen(msg));

        if (st_res != SWD_OK || st_clr != SWD_OK || st_res_rd != SWD_OK ||
            (dhcsr_res & DHCSR_S_HALT) != 0) {
            transport_send_event((const uint8_t *)"DBG:RESUME_FAIL\r\n", 17);
            lcd_set_state("RESUME FAULT");
            lcd_set_error("STILL HALTED");
            current_state = ERROR;
            break;
        }

        transport_send_event((const uint8_t *)"DBG:RESUME_OK\r\n", 15);
        current_state = IDLE;
        break;
    }
    case ERROR:
        printf("Estado: ERROR\n");

        lcd_set_state("\001 ERROR \001");
        lcd_set_error("BUS UNRESPONSIVE");

        for (int i = 0; i < 3000; i += 10) {
            transport_usb_task();
            sleep_ms(10);
        }

        bool tela_acesa = true;
        while (1) {
            tela_acesa = !tela_acesa;

            if (tela_acesa) {
                lcd_set_state("\001SYSTEM HALT\001");
                lcd_set_error("BUS UNRESPONSIVE");
            } else {
                lcd_set_state("");
            }

            for (int j = 0; j < 500; j += 10) {
                transport_usb_task();
                sleep_ms(10);
            }
        }

    case WATCHDOG_RESET:
        lcd_set_state("WATCHDOG RESET");
        lcd_set_error("RECOVERING...");
        transport_set_watchdog_flag();
        current_state = PLATFORM_INIT;
        break;

    default:
        break;
    }
}
