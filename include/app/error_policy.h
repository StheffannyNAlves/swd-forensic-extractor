#ifndef ERROR_POLICY_H
#define ERROR_POLICY_H

#include "app/probe_state.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define ERROR_POLICY_LUT_VERSION "1.0.0"

typedef enum {
    ERR_S002 = 0x1002,
    ERR_S004 = 0x1004,
    ERR_S101 = 0x1101,
    ERR_S102 = 0x1102,
    ERR_S103 = 0x1103,
    ERR_S104 = 0x1104,
    ERR_T003 = 0x2003,
    ERR_Q001 = 0x3001,
    ERR_Q002 = 0x3002,
    ERR_Q003 = 0x3003,
    ERR_M001 = 0x4001,
    ERR_M002 = 0x4002,
    ERR_M003 = 0x4003,
    ERR_M004 = 0x4004,
    ERR_M005 = 0x4005,
    ERR_C001 = 0x5001,
    ERR_C004 = 0x5004,
    ERR_F001 = 0x6001,
    ERR_F002 = 0x6002,
    ERR_F003 = 0x6003,
    ERR_F004 = 0x6004,
    ERR_F005 = 0x6005
} dolos_error_code_t;

typedef enum { SEVERITY_INFO = 0, SEVERITY_WARN, SEVERITY_ERROR, SEVERITY_FATAL } error_severity_t;

typedef enum {
    ACTION_RETRY = 0,
    ACTION_ABORT,
    ACTION_WARN_CONTINUE,
    ACTION_FATAL_HALT
} error_action_t;

typedef struct {
    void (*contain_target)(void);
    void (*on_error_log)(const char *code_str, error_severity_t severity, error_action_t action);
} error_hooks_t;

typedef struct error_entry_s error_entry_t;

struct error_entry_s {
    uint16_t code;
    const char *code_str;
    error_severity_t severity;
    error_action_t action;
    fsm_state next_state;
    void (*handler)(const error_entry_t *entry, const error_hooks_t *hooks);
};

typedef struct {
    const char *code_str;
    error_severity_t severity;
    error_action_t action;
    fsm_state next_state;
    bool matched_lut;
} error_decision_t;

error_decision_t error_policy(uint16_t code, const error_hooks_t *hooks);
size_t error_policy_table_size(void);
const error_entry_t *error_policy_table_entry(size_t index);
const char *error_severity_str(error_severity_t severity);
const char *error_action_str(error_action_t action);

#endif