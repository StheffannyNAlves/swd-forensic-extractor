#include "app/error_policy.h"
#include "app/probe_state.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static int mock_release_calls = 0;
static int mock_log_calls = 0;
static const char *mock_last_code = NULL;

static void mock_release_run(void) { mock_release_calls++; }

static void mock_log(const char *code_str, error_severity_t sev, error_action_t act) {
    (void)sev;
    (void)act;
    mock_log_calls++;
    mock_last_code = code_str;
}

static void reset_mocks(void) {
    mock_release_calls = 0;
    mock_log_calls = 0;
    mock_last_code = NULL;
}

int main(void) {
    const error_hooks_t hooks = {mock_release_run, mock_log};
    size_t n = error_policy_table_size();
    assert(n > 0);
    assert(strlen(DOLOS_LUT_VERSION) > 0);

    for (size_t i = 0; i < n; i++) {
        const error_entry_t *e = error_policy_table_entry(i);
        assert(e != NULL);

        reset_mocks();
        error_decision_t d = error_policy(e->code, &hooks);
        assert(d.matched_lut == true);
        assert(d.severity == e->severity);
        assert(d.action == e->action);
        assert(d.next_state == e->next_state);
        assert(strcmp(d.code_str, e->code_str) == 0);
        assert(mock_log_calls == 1);

        bool expects_release = (e->action == ACTION_ABORT || e->action == ACTION_FATAL_HALT);
        assert(mock_release_calls == (expects_release ? 1 : 0));
    }

    const uint16_t invalid_codes[] = {0x0000, 0x00FF, 0x1234, 0x9999, 0xDEAD, 0xFFFF};
    for (size_t i = 0; i < sizeof(invalid_codes) / sizeof(invalid_codes[0]); i++) {
        reset_mocks();
        error_decision_t d = error_policy(invalid_codes[i], &hooks);
        assert(d.matched_lut == false);
        assert(d.severity == SEVERITY_FATAL);
        assert(d.action == ACTION_FATAL_HALT);
        assert(d.next_state == ERROR);
        assert(strcmp(d.code_str, "F005") == 0);
        assert(mock_release_calls == 1);
        assert(mock_log_calls == 1);
    }

    probe_state_t ps = {0};
    probe_state_refresh_lock(&ps);
    assert(ps.safe_read_locked == false);

    ps.core0_halted = true;
    probe_state_refresh_lock(&ps);
    assert(ps.safe_read_locked == false);

    ps.core1_halted = true;
    probe_state_refresh_lock(&ps);
    assert(ps.safe_read_locked == false);

    ps.xip_ready = true;
    probe_state_refresh_lock(&ps);
    assert(ps.safe_read_locked == true);

    probe_state_reset(&ps);
    assert(ps.safe_read_locked == false);

    printf("[PASS] LUT v%s (%zu entradas) + 6 fallbacks fatais + Safe-Read OK!\n",
           DOLOS_LUT_VERSION, n);
    return 0;
}