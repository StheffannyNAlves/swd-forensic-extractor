#include "app/error_policy.h"
#include <stddef.h>

static void handle_log_only(const error_entry_t *entry, const error_hooks_t *hooks) {
    if (hooks != NULL && hooks->on_error_log != NULL) {
        hooks->on_error_log(entry->code_str, entry->severity, entry->action);
    }
}

static void handle_contain_and_log(const error_entry_t *entry, const error_hooks_t *hooks) {
    if (hooks != NULL && hooks->contain_target != NULL) {
        hooks->contain_target();
    }
    if (hooks != NULL && hooks->on_error_log != NULL) {
        hooks->on_error_log(entry->code_str, entry->severity, entry->action);
    }
}

static const error_entry_t error_table[] = {
    {ERR_S002, "S002", SEVERITY_ERROR, ACTION_ABORT, ABORT, handle_contain_and_log},
    {ERR_S004, "S004", SEVERITY_ERROR, ACTION_ABORT, ABORT, handle_contain_and_log},
    {ERR_S101, "S101", SEVERITY_WARN, ACTION_RETRY, IDLE, handle_log_only},
    {ERR_S102, "S102", SEVERITY_ERROR, ACTION_ABORT, ABORT, handle_contain_and_log},
    {ERR_S103, "S103", SEVERITY_ERROR, ACTION_ABORT, ABORT, handle_contain_and_log},
    {ERR_S104, "S104", SEVERITY_ERROR, ACTION_ABORT, ABORT, handle_contain_and_log},
    {ERR_T003, "T003", SEVERITY_ERROR, ACTION_ABORT, ABORT, handle_contain_and_log},
    {ERR_Q001, "Q001", SEVERITY_ERROR, ACTION_ABORT, ABORT, handle_contain_and_log},
    {ERR_Q002, "Q002", SEVERITY_ERROR, ACTION_ABORT, ABORT, handle_contain_and_log},
    {ERR_Q003, "Q003", SEVERITY_ERROR, ACTION_ABORT, ABORT, handle_contain_and_log},
    {ERR_M001, "M001", SEVERITY_ERROR, ACTION_ABORT, ABORT, handle_contain_and_log},
    {ERR_M002, "M002", SEVERITY_ERROR, ACTION_ABORT, ABORT, handle_contain_and_log},
    {ERR_M003, "M003", SEVERITY_ERROR, ACTION_ABORT, ABORT, handle_contain_and_log},
    {ERR_M004, "M004", SEVERITY_FATAL, ACTION_FATAL_HALT, ERROR, handle_contain_and_log},
    {ERR_M005, "M005", SEVERITY_ERROR, ACTION_ABORT, ABORT, handle_contain_and_log},
    {ERR_C001, "C001", SEVERITY_ERROR, ACTION_ABORT, ABORT, handle_contain_and_log},
    {ERR_C004, "C004", SEVERITY_ERROR, ACTION_ABORT, ABORT, handle_contain_and_log},
    {ERR_F001, "F001", SEVERITY_FATAL, ACTION_FATAL_HALT, ERROR, handle_contain_and_log},
    {ERR_F002, "F002", SEVERITY_FATAL, ACTION_FATAL_HALT, ERROR, handle_contain_and_log},
    {ERR_F003, "F003", SEVERITY_FATAL, ACTION_FATAL_HALT, ERROR, handle_contain_and_log},
    {ERR_F004, "F004", SEVERITY_FATAL, ACTION_FATAL_HALT, ERROR, handle_contain_and_log},
    {ERR_F005, "F005", SEVERITY_FATAL, ACTION_FATAL_HALT, ERROR, handle_contain_and_log},
};

static const error_entry_t fallback_entry = {ERR_F005,          "F005", SEVERITY_FATAL,
                                             ACTION_FATAL_HALT, ERROR,  handle_contain_and_log};

const char *error_severity_str(error_severity_t severity) {
    switch (severity) {
    case SEVERITY_INFO:
        return "INFO";
    case SEVERITY_WARN:
        return "WARN";
    case SEVERITY_ERROR:
        return "ERROR";
    case SEVERITY_FATAL:
        return "FATAL";
    default:
        return "UNKNOWN";
    }
}

const char *error_action_str(error_action_t action) {
    switch (action) {
    case ACTION_RETRY:
        return "RETRY";
    case ACTION_ABORT:
        return "ABORT";
    case ACTION_WARN_CONTINUE:
        return "WARN";
    case ACTION_FATAL_HALT:
        return "FATAL";
    default:
        return "UNKNOWN";
    }
}

size_t error_policy_table_size(void) { return sizeof(error_table) / sizeof(error_table[0]); }

const error_entry_t *error_policy_table_entry(size_t index) {
    if (index >= error_policy_table_size()) {
        return NULL;
    }
    return &error_table[index];
}

error_decision_t error_policy(uint16_t code, const error_hooks_t *hooks) {
    for (size_t i = 0; i < error_policy_table_size(); i++) {
        if (error_table[i].code == code) {
            if (error_table[i].handler != NULL) {
                error_table[i].handler(&error_table[i], hooks);
            }
            error_decision_t d = {
                error_table[i].code_str,
                error_table[i].severity,
                error_table[i].action,
                error_table[i].next_state,
                true,
            };
            return d;
        }
    }

    fallback_entry.handler(&fallback_entry, hooks);
    error_decision_t d = {
        fallback_entry.code_str,
        fallback_entry.severity,
        fallback_entry.action,
        fallback_entry.next_state,
        false,
    };
    return d;
}