#ifndef PROBE_STATE_H
#define PROBE_STATE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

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
    IDLE,
    ABORT,
    ERROR,
    WATCHDOG_RESET
} fsm_state;

typedef struct {
    fsm_state fsm;
    bool target_contained;
    bool core0_halted;
    bool core1_halted;
    bool xip_ready;
    bool safe_read_locked;
    uint16_t last_error_code;
} probe_state_t;

static inline void probe_state_reset_session(probe_state_t *st) {
    if (st == NULL) {
        return;
    }
    st->target_contained = false;
    st->core0_halted = false;
    st->core1_halted = false;
    st->xip_ready = false;
    st->safe_read_locked = false;
}

static inline void probe_state_refresh_lock(probe_state_t *st) {
    if (st == NULL) {
        return;
    }
    st->safe_read_locked =
        (st->target_contained && st->core0_halted && st->core1_halted && st->xip_ready);
}

#endif