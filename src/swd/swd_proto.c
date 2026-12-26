#define SWD_PROTO_C
#include "swd/swd_proto.h"
#include "swd/swd_phy.h"
#include <stdint.h>

// Validated SWD v2 multidrop entry sequence (Core 1 only):
// line_reset -> swd_wake_dormant -> line_reset -> TARGETSEL -> 2 idle cycles.
void swd_enter_swd_mode(void) {
    line_reset();
    swd_wake_dormant();

    line_reset();

    swd_write_targetsel(CORE0_INSTANCE_ID);

    writebit(0); // Idle cycle 1
    writebit(0); // Idle cycle 2
}

// Even parity: returns 1 when bit count is odd, 0 when even (ADIv5 §B4.3).
static uint8_t calculate_parity(uint32_t apndp, uint8_t rnw, uint8_t a2, uint8_t a3) {
    uint8_t count = (apndp & 1) + (rnw & 1) + (a2 & 1) + (a3 & 1);
    return (count % 2) != 0 ? 1 : 0;
}

static void send_request(uint8_t apndp, uint8_t rnw, uint8_t a2, uint8_t a3) {
    uint8_t request_packet = 0;
    uint8_t parity = calculate_parity(apndp, rnw, a2, a3);

    request_packet |= (1 << 0);      // Start
    request_packet |= (apndp << 1);  // APnDP
    request_packet |= (rnw << 2);    // RnW
    request_packet |= (a2 << 3);     // A2
    request_packet |= (a3 << 4);     // A3
    request_packet |= (parity << 5); // Parity
    request_packet |= (0 << 6);      // Stop
    request_packet |= (1 << 7);      // Park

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

    if (ack == 0b001) { // ACK OK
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

uint32_t swd_read_idcode(void) {
    return swd_read(0, 0, 1); // APnDP = 0 (DP), addr = 0x00 (DPIDR), RnW = 1 (read)
}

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
    return ack; // Abort on WAIT or FAULT
}

void swd_write_targetsel(uint32_t target_id) {
    // Request header: DP, Write, addr 0x0C (A2=1, A3=1) -> 0x99
    send_request(0, 0, 1, 1);

    // 1-cycle turnaround: host releases SWDIO
    turnaround_host_to_target();

    // SWD v2 TARGETSEL returns no ACK; clock 3 dummy cycles and discard
    readbit();
    readbit();
    readbit();

    turnaround_target_to_host();

    write_data(target_id);
    writebit(calculate_data_parity(target_id));
}

/**
 * @brief Tira o alvo do estado Dormant e seleciona o modo SWD (ADIv5.2 §B5.3).
 *
 * Sequência: 8 bits HIGH -> Selection Alert (128 bits) -> 4 bits LOW
 * -> código de ativação SWD de 8 bits (0x1A LSB-first).
 */
void swd_wake_dormant(void) {
    // Mínimo de 8 ciclos em HIGH (ADIv5 §B5.3)
    for (int i = 0; i < 8; i++) {
        writebit(1);
    }

    // Selection Alert Sequence (128 bits, LSB-first)
    static const uint8_t alert_seq[16] = {0x92, 0xf3, 0x09, 0x62, 0x95, 0x2d, 0x85, 0x86,
                                          0xe9, 0xaf, 0xdd, 0xe3, 0xa2, 0x0e, 0xbc, 0x19};

    for (int i = 0; i < 16; i++) {
        for (int j = 0; j < 8; j++) {
            writebit((alert_seq[i] >> j) & 1);
        }
    }

    // Break do protocolo (4 ciclos em LOW)
    for (int i = 0; i < 4; i++) {
        writebit(0);
    }

    // Código de ativação SWD (0x1A, 8 bits)
    // Sequência transmitida LSB-first: 0, 1, 0, 1, 1, 0, 0, 0
    for (int i = 0; i < 8; i++) {
        writebit((0x1A >> i) & 1);
    }
}
