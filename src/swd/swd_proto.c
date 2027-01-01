#define SWD_PROTO_C
#include "swd/swd_proto.h"
#include "swd/swd_phy.h"
#include <stddef.h>
#include <stdint.h>

#define SWD_MAX_WAIT_RETRIES 8

void swd_enter_swd_mode(void) {
    line_reset();
    swd_wake_dormant();

    line_reset();

    swd_write_targetsel(CORE0_INSTANCE_ID);

    writebit(0);
    writebit(0);
}

static uint8_t calculate_parity(uint32_t apndp, uint8_t rnw, uint8_t a2, uint8_t a3) {
    uint8_t count = (apndp & 1) + (rnw & 1) + (a2 & 1) + (a3 & 1);
    return (count % 2) != 0 ? 1 : 0;
}

static void send_request(uint8_t apndp, uint8_t rnw, uint8_t a2, uint8_t a3) {
    uint8_t request_packet = 0;
    uint8_t parity = calculate_parity(apndp, rnw, a2, a3);

    request_packet |= (1 << 0);
    request_packet |= (apndp << 1);
    request_packet |= (rnw << 2);
    request_packet |= (a2 << 3);
    request_packet |= (a3 << 4);
    request_packet |= (parity << 5);
    request_packet |= (0 << 6);
    request_packet |= (1 << 7);

    for (int i = 0; i < 8; i++) {
        writebit((request_packet >> i) & 1);
    }
}

static uint32_t read_data(void) {
    uint32_t data = 0;
    for (int i = 0; i < 32; i++) {
        data |= (readbit() << i);
    }
    return data;
}

static void write_data(uint32_t data) {
    for (int i = 0; i < 32; i++) {
        writebit((data >> i) & 1);
    }
}

static uint8_t calculate_data_parity(uint32_t data) {
    uint8_t parity = 0;
    for (int i = 0; i < 32; i++) {
        parity ^= (data >> i) & 1;
    }
    return parity;
}

swd_status_t swd_read(uint8_t apndp, uint8_t addr, uint32_t *out_data) {
    if (out_data == NULL) {
        return SWD_PROTO_ERR;
    }

    uint8_t a2 = (addr >> 2) & 1;
    uint8_t a3 = (addr >> 3) & 1;

    for (int attempt = 0; attempt < SWD_MAX_WAIT_RETRIES; attempt++) {
        send_request(apndp, 1, a2, a3);
        turnaround_host_to_target();

        uint8_t ack = 0;
        for (int i = 0; i < 3; i++) {
            ack |= (readbit() << i);
        }

        if (ack == 0b001) {
            uint32_t data = read_data();
            uint8_t parity = readbit();
            turnaround_target_to_host();

            if (parity == calculate_data_parity(data)) {
                *out_data = data;
                return SWD_OK;
            }
            return SWD_PARITY_ERR;
        }

        turnaround_target_to_host();

        if (ack == 0b010) {
            continue;
        }
        if (ack == 0b100) {
            return SWD_FAULT;
        }
        return SWD_PROTO_ERR;
    }

    return SWD_WAIT;
}

uint32_t swd_read_idcode(void) {
    uint32_t idcode = 0xFFFFFFFF;
    if (swd_read(0, 0x00, &idcode) != SWD_OK) {
        return 0xFFFFFFFF;
    }
    return idcode;
}
swd_status_t swd_write(uint8_t apndp, uint8_t addr, uint32_t data_to_write) {
    uint8_t a2 = (addr >> 2) & 1;
    uint8_t a3 = (addr >> 3) & 1;
    for (int attempt = 0; attempt < SWD_MAX_WAIT_RETRIES; attempt++) {
        send_request(apndp, 0, a2, a3);
        turnaround_host_to_target();
        uint8_t ack = 0;
        for (int i = 0; i < 3; i++) {
            ack |= (readbit() << i);
        }
        turnaround_target_to_host();
        if (ack == 0b001) {
            write_data(data_to_write);
            writebit(calculate_data_parity(data_to_write));
            for (int i = 0; i < 8; i++) {
                writebit(0);
            }
            return SWD_OK;
        }
        if (ack == 0b010) {
            continue;
        }
        if (ack == 0b100) {
            return SWD_FAULT;
        }
        return SWD_PROTO_ERR;
    }
    return SWD_WAIT;
}

void swd_write_targetsel(uint32_t target_id) {
    send_request(0, 0, 1, 1);

    turnaround_host_to_target();

    readbit();
    readbit();
    readbit();

    turnaround_target_to_host();

    write_data(target_id);
    writebit(calculate_data_parity(target_id));
}

void swd_wake_dormant(void) {
    for (int i = 0; i < 8; i++) {
        writebit(1);
    }

    static const uint8_t alert_seq[16] = {0x92, 0xf3, 0x09, 0x62, 0x95, 0x2d, 0x85, 0x86,
                                          0xe9, 0xaf, 0xdd, 0xe3, 0xa2, 0x0e, 0xbc, 0x19};

    for (int i = 0; i < 16; i++) {
        for (int j = 0; j < 8; j++) {
            writebit((alert_seq[i] >> j) & 1);
        }
    }

    for (int i = 0; i < 4; i++) {
        writebit(0);
    }

    for (int i = 0; i < 8; i++) {
        writebit((0x1A >> i) & 1);
    }
}

swd_status_t swd_dp_power_up(uint32_t *out_ctrl_stat) {
    swd_status_t st = swd_clean_erros();
    if (st != SWD_OK) {
        return st;
    }

    st = swd_write(0, DP_REG_SELECT, 0x00000000U);
    if (st != SWD_OK) {
        return st;
    }

    st = swd_write(0, DP_REG_CTRL_STAT, 0x50000000U);
    if (st != SWD_OK) {
        return st;
    }

    uint32_t ctrl_stat = 0;
    for (int i = 0; i < 100; i++) {
        st = swd_read(0, DP_REG_CTRL_STAT, &ctrl_stat);
        if (st != SWD_OK) {
            return st;
        }
        if ((ctrl_stat & 0xA0000000U) == 0xA0000000U) {
            if (out_ctrl_stat != NULL) {
                *out_ctrl_stat = ctrl_stat;
            }
            return SWD_OK;
        }
    }

    return SWD_WAIT;
}
swd_status_t swd_ap_read_idr(uint32_t *out_idr) {
    if (out_idr == NULL) {
        return SWD_PROTO_ERR;
    }

    swd_status_t st = swd_write(0, DP_REG_SELECT, 0x000000F0U);
    if (st != SWD_OK) {
        return st;
    }

    uint32_t dummy = 0;
    st = swd_read(1, AP_REG_IDR, &dummy);
    if (st != SWD_OK) {
        return st;
    }

    return swd_read(0, DP_REG_RDBUFF, out_idr);
}

swd_status_t swd_mem_init(void) {
    swd_status_t st = swd_write(0, DP_REG_SELECT, 0x00000000U);
    if (st != SWD_OK) {
        return st;
    }

    return swd_write(1, AP_REG_CSW, AP_CSW_WORD_NO_INC);
}

swd_status_t swd_mem_read32(uint32_t addr, uint32_t *out_val) {
    if (out_val == NULL) {
        return SWD_PROTO_ERR;
    }

    swd_status_t st = swd_write(1, AP_REG_TAR, addr);
    if (st != SWD_OK) {
        return st;
    }

    uint32_t dummy = 0;
    st = swd_read(1, AP_REG_DRW, &dummy);
    if (st != SWD_OK) {
        return st;
    }

    return swd_read(0, DP_REG_RDBUFF, out_val);
}
swd_status_t swd_mem_write32(uint32_t addr, uint32_t val) {
    swd_status_t st = swd_write(1, AP_REG_TAR, addr);
    if (st != SWD_OK) {
        return st;
    }

    return swd_write(1, AP_REG_DRW, val);
}

swd_status_t swd_clean_erros(void) { return swd_write(0, DP_REG_ABORT, DP_ABORT_CLEAR_ALL); }

swd_status_t swd_select_target(uint32_t target_id, uint32_t *out_dpidr) {
    line_reset();
    swd_write_targetsel(target_id);
    writebit(0);
    writebit(0);

    uint32_t dpidr = 0;
    swd_status_t st = swd_read(0, DP_REG_DPIDR, &dpidr);
    if (st != SWD_OK) {
        return st;
    }
    if (out_dpidr != NULL) {
        *out_dpidr = dpidr;
    }
    if (dpidr != DPIDR_EXPECTED) {
        return SWD_PROTO_ERR;
    }
    return SWD_OK;
}

swd_status_t swd_read_dlpidr(uint32_t *out_dlpidr) {
    if (out_dlpidr == NULL) {
        return SWD_PROTO_ERR;
    }

    swd_status_t st = swd_write(0, DP_REG_SELECT, DP_SELECT_BANK_DLPIDR);
    if (st != SWD_OK) {
        return st;
    }

    swd_status_t st_rd = swd_read(0, DP_REG_DLPIDR, out_dlpidr);
    swd_status_t st_rst = swd_write(0, DP_REG_SELECT, DP_SELECT_BANK_DEFAULT);
    return (st_rd != SWD_OK) ? st_rd : st_rst;
}
swd_status_t swd_mem_read_block(uint32_t addr, uint32_t *out_buf, uint32_t word_count) {
    if (out_buf == NULL || (addr & 0x3U) != 0U || word_count == 0U || word_count > 256U ||
        ((addr & 0x3FFU) + (word_count * 4U)) > 0x400U) {
        return SWD_PROTO_ERR;
    }

    swd_status_t st = swd_write(0, DP_REG_SELECT, DP_SELECT_BANK_DEFAULT);
    if (st != SWD_OK) {
        return st;
    }

    st = swd_write(1, AP_REG_CSW, AP_CSW_WORD_INC);
    if (st != SWD_OK) {
        return st;
    }

    st = swd_write(1, AP_REG_TAR, addr);
    if (st == SWD_OK) {
        uint32_t dummy = 0;
        st = swd_read(1, AP_REG_DRW, &dummy);
    }

    for (uint32_t i = 0; st == SWD_OK && i < (word_count - 1U); i++) {
        st = swd_read(1, AP_REG_DRW, &out_buf[i]);
    }

    if (st == SWD_OK) {
        st = swd_read(0, DP_REG_RDBUFF, &out_buf[word_count - 1U]);
    }

    swd_status_t st_rst = swd_write(1, AP_REG_CSW, AP_CSW_WORD_NO_INC);
    return (st != SWD_OK) ? st : st_rst;
}

swd_status_t swd_rescue_reset(uint32_t *out_dpidr) {
    line_reset();
    swd_wake_dormant();
    line_reset();

    swd_write_targetsel(RESCUE_INSTANCE_ID);

    writebit(0);
    writebit(0);

    uint32_t dpidr = 0;
    swd_status_t st = swd_read(0, DP_REG_DPIDR, &dpidr);
    if (st != SWD_OK) {
        return st;
    }

    if (out_dpidr != NULL) {
        *out_dpidr = dpidr;
    }

    st = swd_clean_erros();
    if (st != SWD_OK) {
        return st;
    }

    st = swd_write(0, DP_REG_SELECT, DP_SELECT_BANK_DEFAULT);
    if (st != SWD_OK) {
        return st;
    }

    st = swd_write(0, DP_REG_CTRL_STAT, CDBGPWRUPREQ);
    if (st != SWD_OK) {
        return st;
    }

    uint32_t ctrl_stat = 0;
    int tries = 0;
    for (; tries < 100; tries++) {
        st = swd_read(0, DP_REG_CTRL_STAT, &ctrl_stat);
        if (st != SWD_OK) {
            return st;
        }
        if ((ctrl_stat & CDBGPWRUPACK) != 0U) {
            break;
        }
    }
    if (tries == 100) {
        return SWD_WAIT;
    }

    st = swd_write(0, DP_REG_CTRL_STAT, 0x00000000U);
    if (st != SWD_OK) {
        return st;
    }

    for (tries = 0; tries < 100; tries++) {
        st = swd_read(0, DP_REG_CTRL_STAT, &ctrl_stat);
        if (st != SWD_OK) {
            return st;
        }
        if ((ctrl_stat & CDBGPWRUPACK) == 0U) {
            return SWD_OK;
        }
    }

    return SWD_WAIT;
}
