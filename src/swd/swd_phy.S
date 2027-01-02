.syntax unified
    .cpu cortex-m0plus
    .thumb

    .set DOLOS_PIN_SWCLK, 2
    .set DOLOS_PIN_SWDIO, 3
    .set SWD_HALF_PERIOD, 200

    .global swd_phy_init
    .type swd_phy_init, %function
    .global readbit
    .type readbit, %function
    .global writebit
    .type writebit, %function
    .global turnaround_host_to_target
    .type turnaround_host_to_target, %function
    .global turnaround_target_to_host
    .type turnaround_target_to_host, %function
    .global line_reset
    .type line_reset, %function

swd_phy_init:
    PUSH {r4, lr}

    LDR r1, =0xD0000000
    MOVS r2, #(1 << DOLOS_PIN_SWCLK) | (1 << DOLOS_PIN_SWDIO)
    STR r2, [r1, #0x24]

    MOVS r2, #(1 << DOLOS_PIN_SWCLK)
    STR r2, [r1, #0x18]

    MOVS r2, #(1 << DOLOS_PIN_SWDIO)
    STR r2, [r1, #0x14]

    POP {r4, pc}
    .ltorg

writebit:
    PUSH {r4, r5, lr}

    LDR r1, =0xD0000000
    MOVS r2, #(1 << DOLOS_PIN_SWCLK)
    MOVS r3, #(1 << DOLOS_PIN_SWDIO)

    STR r2, [r1, #0x18]

    LSLS r4, r0, #DOLOS_PIN_SWDIO
    SUBS r5, r3, r4

    STR r4, [r1, #0x14]
    STR r5, [r1, #0x18]

    MOVS r4, #SWD_HALF_PERIOD
1:  SUBS r4, r4, #1
    BNE 1b

    STR r2, [r1, #0x14]

    MOVS r4, #SWD_HALF_PERIOD
2:  SUBS r4, r4, #1
    BNE 2b

    STR r2, [r1, #0x18]

    POP {r4, r5, pc}
    .ltorg

readbit:
    PUSH {r4, lr}

    LDR r1, =0xD0000000
    MOVS r2, #(1 << DOLOS_PIN_SWCLK)
    MOVS r3, #(1 << DOLOS_PIN_SWDIO)

    STR r3, [r1, #0x28]
    STR r2, [r1, #0x18]

    MOVS r4, #SWD_HALF_PERIOD
1:  SUBS r4, r4, #1
    BNE 1b

    LDR r0, [r1, #0x004]
    LSRS r0, r0, #DOLOS_PIN_SWDIO
    MOVS r4, #1
    ANDS r0, r0, r4

    STR r2, [r1, #0x14]

    MOVS r4, #SWD_HALF_PERIOD
2:  SUBS r4, r4, #1
    BNE 2b

    STR r2, [r1, #0x18]

    POP {r4, pc}
    .ltorg

turnaround_host_to_target:
    PUSH {r4, r5, lr}
    LDR  r1, =0xD0000000
    MOVS r2, #(1 << DOLOS_PIN_SWDIO)
    MOVS r4, #(1 << DOLOS_PIN_SWCLK)

    STR  r2, [r1, #0x28]
    STR  r4, [r1, #0x18]

    MOVS r5, #SWD_HALF_PERIOD
1:  SUBS r5, r5, #1
    BNE  1b

    STR  r4, [r1, #0x14]
    MOVS r5, #SWD_HALF_PERIOD
2:  SUBS r5, r5, #1
    BNE  2b

    STR  r4, [r1, #0x18]
    POP  {r4, r5, pc}
    .ltorg

turnaround_target_to_host:
    PUSH {r4, r5, lr}
    LDR  r1, =0xD0000000
    MOVS r2, #(1 << DOLOS_PIN_SWDIO)
    MOVS r4, #(1 << DOLOS_PIN_SWCLK)

    STR  r4, [r1, #0x18]

    MOVS r5, #SWD_HALF_PERIOD
1:  SUBS r5, r5, #1
    BNE  1b

    STR  r4, [r1, #0x14]
    MOVS r5, #SWD_HALF_PERIOD
2:  SUBS r5, r5, #1
    BNE  2b

    STR  r4, [r1, #0x18]
    STR  r2, [r1, #0x24]

    POP  {r4, r5, pc}
    .ltorg

line_reset:
    PUSH {r4, r5, lr}

    MOVS r4, #64
1:  MOVS r0, #1
    BL   writebit
    SUBS r4, r4, #1
    BNE  1b

    MOVS r4, #8
2:  MOVS r0, #0
    BL   writebit
    SUBS r4, r4, #1
    BNE  2b

    POP  {r4, r5, pc}
    .ltorg
