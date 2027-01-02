#include "app/app.h"
#include "app/dump_buffer.h"
#include "hardware/sync.h"
#include "opcodes/ipc_opcodes.h"
#include "pico/multicore.h"
#include "pico/stdlib.h"
#include "swd/swd_phy.h"
#include "swd/swd_proto.h"
#include <stdbool.h>
#include <stdio.h>

uint32_t dolos_dump_buf[DOLOS_DUMP_BANKS][DOLOS_BLOCK_WORDS] __attribute__((aligned(4)));

void core1_entry(void) {
    gpio_set_function(2, GPIO_FUNC_SIO);
    gpio_set_function(3, GPIO_FUNC_SIO);
    gpio_pull_up(3);
    swd_phy_init();

    while (1) {
        uint32_t opcode = multicore_fifo_pop_blocking();

        switch (opcode) {
        case CMD_CORE1_ENTER_SWD: {
            swd_enter_swd_mode();

            multicore_fifo_push_blocking(RESP_CORE1_OK);
            break;
        }
        case CMD_CORE1_PING: {
            multicore_fifo_push_blocking(RESP_CORE1_PONG);
            break;
        }
        case CMD_CORE1_READ_IDCODE: {
            uint32_t idcode = swd_read_idcode();
            multicore_fifo_push_blocking(idcode);
            break;
        }

        case CMD_CORE1_DP_POWER_UP: {
            uint32_t ctrl_stat = 0;
            swd_status_t st = swd_dp_power_up(&ctrl_stat);
            multicore_fifo_push_blocking((uint32_t)st);
            multicore_fifo_push_blocking(ctrl_stat);
            break;
        }

        case CMD_CORE1_MEM_INIT: {
            uint32_t idr = 0;
            swd_status_t st = swd_ap_read_idr(&idr);
            if (st == SWD_OK) {
                st = swd_mem_init();
            }
            multicore_fifo_push_blocking((uint32_t)st);
            multicore_fifo_push_blocking(idr);
            break;
        }
        case CMD_CORE1_MEM_READ32: {
            uint32_t addr = multicore_fifo_pop_blocking();
            uint32_t val = 0;
            swd_status_t st = swd_mem_read32(addr, &val);
            multicore_fifo_push_blocking((uint32_t)st);
            multicore_fifo_push_blocking(val);
            break;
        }

        case CMD_CORE1_MEM_WRITE32: {
            uint32_t addr = multicore_fifo_pop_blocking();
            uint32_t val = multicore_fifo_pop_blocking();
            swd_status_t st = swd_mem_write32(addr, val);
            multicore_fifo_push_blocking((uint32_t)st);
            break;
        }
        case CMD_CORE1_SELECT_TARGET: {
            uint32_t target_id = multicore_fifo_pop_blocking();
            uint32_t dpidr = 0;
            swd_status_t st = swd_select_target(target_id, &dpidr);
            if (st == SWD_OK) {
                st = swd_dp_power_up(NULL);
            }
            if (st == SWD_OK) {
                st = swd_mem_init();
            }
            multicore_fifo_push_blocking((uint32_t)st);
            multicore_fifo_push_blocking(dpidr);
            break;
        }
        case CMD_CORE1_READ_DLPIDR: {
            uint32_t dlpidr = 0;
            swd_status_t st = swd_read_dlpidr(&dlpidr);
            multicore_fifo_push_blocking((uint32_t)st);
            multicore_fifo_push_blocking(dlpidr);
            break;
        }
        case CMD_CORE1_READ_BLOCK: {
            uint32_t bank = multicore_fifo_pop_blocking();
            uint32_t addr = multicore_fifo_pop_blocking();
            uint32_t count = multicore_fifo_pop_blocking();
            swd_status_t st = SWD_PROTO_ERR;
            if (bank < DOLOS_DUMP_BANKS) {
                st = swd_mem_read_block(addr, dolos_dump_buf[bank], count);
            }
            __dmb();
            multicore_fifo_push_blocking((uint32_t)st);
            break;
        }

        case CMD_CORE1_RESCUE_RESET: {
            uint32_t dpidr = 0;
            swd_status_t st = swd_rescue_reset(&dpidr);
            multicore_fifo_push_blocking((uint32_t)st);
            multicore_fifo_push_blocking(dpidr);
            break;
        }

        default:
            multicore_fifo_push_blocking(RESP_CORE1_FAIL);
            break;
        }
    }
}
