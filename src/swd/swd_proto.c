#define SWD_PROTO_C
#include "swd/swd_proto.h"
#include "swd/swd_phy.h"
#include <stdint.h>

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

uint32_t swd_read(uint8_t apndp, uint8_t addr, uint8_t rnw) {
    send_request(apndp, rnw, (addr >> 2) & 1, (addr >> 3) & 1);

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
            return data;
        } else {
            return 0xFFFFFFFF;
        }
    } else {
        turnaround_target_to_host();
        return 0xFFFFFFFF;
    }
}

uint32_t swd_read_idcode(void) { return swd_read(0, 0, 1); }

uint8_t swd_write(uint8_t apndp, uint8_t a2, uint8_t a3, uint32_t data_to_write) {
    send_request(apndp, 0, a2, a3);
    turnaround_host_to_target();
    uint8_t ack = 0;
    for (int i = 0; i < 3; i++) {
        ack |= (readbit() << i);
    }

    if (ack == 0b001) {
        turnaround_target_to_host();

        write_data(data_to_write);
        writebit(calculate_data_parity(data_to_write));

        return ack;
    }
    turnaround_target_to_host();
    return ack;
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
