#ifndef PLATFORM_INIT_H
#define PLATFORM_INIT_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint16_t code;
    bool is_fatal;
} dolos_fault_t;

#define ERR_NONE 0x0000
#define B001 0x0101
#define B002 0x0102
#define B003 0x0103
#define B004 0x0104

#define S000 0x0200
#define S001 0x0201
#define S002 0x0202
#define S003 0x0203
#define S004 0x0204
#define S101 0x0211
#define S102 0x0212
#define S103 0x0213
#define S104 0x0214
#define S105 0x0215
#define S106 0x0216
#define S107 0x0217

#define F001 0x0901
#define F002 0x0902
#define F003 0x0903
#define F004 0x0904
#define F005 0x0905

#define U000 0x0300
#define U001 0x0301
#define U002 0x0302
#define U003 0x0303
#define U004 0x0304
#define U005 0x0305
#define U006 0x0306

#define T000 0x0400
#define T001 0x0401
#define T002 0x0402
#define T003 0x0403
#define T004 0x0404

#define Q000 0x0500
#define Q001 0x0501
#define Q002 0x0502
#define Q003 0x0503

#define M000 0x0600
#define M001 0x0601
#define M002 0x0602
#define M003 0x0603
#define M004 0x0604
#define M005 0x0605

#define H000 0x0700
#define H001 0x0701
#define H002 0x0702
#define H003 0x0703
#define H004 0x0704

#define C000 0x0800
#define C001 0x0801
#define C002 0x0802
#define C003 0x0803
#define C004 0x0804
#define C005 0x0805

#define I000 0x0A00
#define I001 0x0A01
#define I002 0x0A02
#define I003 0x0A03
#define I004 0x0A04
#define I005 0x0A05
#define I006 0x0A06
#define I007 0x0A07
#define I008 0x0A08

void platform_led_on(void);

void platform_led_off(void);

bool platform_init(void);

void platform_led_blink(uint8_t n, uint32_t period_ms);

#endif
