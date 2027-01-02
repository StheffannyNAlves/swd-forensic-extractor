#include "app/error_policy.h"
#include "app/probe_state.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static int mock_contain_calls = 0;
static int mock_log_calls = 0;
static const char *mock_last_code = NULL;

static void mock_contain_target(void) { mock_contain_calls++; }

static void mock_log(const char *code_str, error_severity_t sev, error_action_t act) {
    (void)sev;
    (void)act;
    mock_log_calls++;
    mock_last_code = code_str;
}

static void reset_mocks(void) {
    mock_contain_calls = 0;
    mock_log_calls = 0;
    mock_last_code = NULL;
}

static void apply_decision_like_fsm(probe_state_t *ps, const error_decision_t *d) {
    if (d->action == ACTION_ABORT || d->action == ACTION_FATAL_HALT) {
        ps->fsm = d->next_state;
    }
}

int main(void) {
    const error_hooks_t hooks = {mock_contain_target, mock_log};
    size_t n = error_policy_table_size();
    assert(n > 0);
    assert(strlen(ERROR_POLICY_LUT_VERSION) > 0);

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

        bool expects_contain = (e->action == ACTION_ABORT || e->action == ACTION_FATAL_HALT);
        assert(mock_contain_calls == (expects_contain ? 1 : 0));
    }

    /* Valida explicitamente ACTION_RETRY (ERR_S101): nao chama contain_target e preserva estado. */
    reset_mocks();
    probe_state_t retry_ps = {.fsm = MEM_PROBE};
    error_decision_t retry_d = error_policy(ERR_S101, &hooks);
    assert(retry_d.matched_lut == true);
    assert(retry_d.severity == SEVERITY_WARN);
    assert(retry_d.action == ACTION_RETRY);
    assert(retry_d.next_state == IDLE);
    assert(strcmp(retry_d.code_str, "S101") == 0);
    assert(mock_contain_calls == 0);
    assert(mock_log_calls == 1);
    apply_decision_like_fsm(&retry_ps, &retry_d);
    assert(retry_ps.fsm == MEM_PROBE);

    /* Valida F001 (violacao Safe-Read / assert) e F002 (estado invalido). */
    reset_mocks();
    error_decision_t f1_d = error_policy(ERR_F001, &hooks);
    assert(f1_d.matched_lut == true);
    assert(f1_d.severity == SEVERITY_FATAL);
    assert(f1_d.action == ACTION_FATAL_HALT);
    assert(f1_d.next_state == ERROR);
    assert(mock_contain_calls == 1);
    apply_decision_like_fsm(&retry_ps, &f1_d);
    assert(retry_ps.fsm == ERROR);

    reset_mocks();
    error_decision_t f2_d = error_policy(ERR_F002, &hooks);
    assert(f2_d.matched_lut == true);
    assert(f2_d.severity == SEVERITY_FATAL);
    assert(f2_d.action == ACTION_FATAL_HALT);
    assert(f2_d.next_state == ERROR);
    assert(mock_contain_calls == 1);

    const uint16_t invalid_codes[] = {0x0000, 0x00FF, 0x1234, 0x9999, 0xDEAD, 0xFFFF};
    for (size_t i = 0; i < sizeof(invalid_codes) / sizeof(invalid_codes[0]); i++) {
        reset_mocks();
        error_decision_t d = error_policy(invalid_codes[i], &hooks);
        assert(d.matched_lut == false);
        assert(d.severity == SEVERITY_FATAL);
        assert(d.action == ACTION_FATAL_HALT);
        assert(d.next_state == ERROR);
        assert(strcmp(d.code_str, "F005") == 0);
        assert(mock_contain_calls == 1);
        assert(mock_log_calls == 1);
    }

    assert(strcmp(error_severity_str(SEVERITY_INFO), "INFO") == 0);
    assert(strcmp(error_severity_str(SEVERITY_WARN), "WARN") == 0);
    assert(strcmp(error_severity_str(SEVERITY_ERROR), "ERROR") == 0);
    assert(strcmp(error_severity_str(SEVERITY_FATAL), "FATAL") == 0);
    assert(strcmp(error_severity_str((error_severity_t)99), "UNKNOWN") == 0);

    assert(strcmp(error_action_str(ACTION_RETRY), "RETRY") == 0);
    assert(strcmp(error_action_str(ACTION_ABORT), "ABORT") == 0);
    assert(strcmp(error_action_str(ACTION_WARN_CONTINUE), "WARN") == 0);
    assert(strcmp(error_action_str(ACTION_FATAL_HALT), "FATAL") == 0);
    assert(strcmp(error_action_str((error_action_t)99), "UNKNOWN") == 0);

    probe_state_t ps = {.fsm = XIP_PROBE};
    probe_state_refresh_lock(&ps);
    assert(ps.safe_read_locked == false);

    /* Caso negativo: cores e XIP prontos, mas sem target_contained continua bloqueado. */
    ps.target_contained = false;
    ps.core0_halted = true;
    ps.core1_halted = true;
    ps.xip_ready = true;
    probe_state_refresh_lock(&ps);
    assert(ps.safe_read_locked == false);

    ps.target_contained = true;
    probe_state_refresh_lock(&ps);
    assert(ps.safe_read_locked == true);

    /* Teste progressivo: cada requisito isolado nao libera sem os demais. */
    probe_state_reset_session(&ps);
    assert(ps.target_contained == false);
    assert(ps.core0_halted == false);
    assert(ps.core1_halted == false);
    assert(ps.xip_ready == false);
    assert(ps.safe_read_locked == false);
    assert(ps.fsm == XIP_PROBE);

    ps.target_contained = true;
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

    printf("[PASS] LUT v%s (%zu entradas) + ACTION_RETRY + 6 fallbacks + Safe-Read OK!\n",
           ERROR_POLICY_LUT_VERSION, n);
    return 0;
}