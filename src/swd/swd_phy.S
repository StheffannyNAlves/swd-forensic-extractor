.syntax unified
    .cpu cortex-m0plus
    .thumb

    .set DOLOS_PIN_SWCLK, 2
    .set DOLOS_PIN_SWDIO, 3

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

    @ Registradores SIO (base 0xD0000000, acesso em 1 ciclo no Cortex-M0+)
    @ SIO_GPIO_IN       = 0x004
    @ SIO_GPIO_OUT_SET  = 0x014
    @ SIO_GPIO_OUT_CLR  = 0x018
    @ SIO_GPIO_OE_SET   = 0x024
    @ SIO_GPIO_OE_CLR   = 0x028

@ Configura SWCLK e SWDIO como saída em estado idle (SWCLK LOW, SWDIO HIGH)
swd_phy_init:
    PUSH {r4, lr}

    LDR r1, =0xD0000000
    MOVS r2, #(1 << DOLOS_PIN_SWCLK) | (1 << DOLOS_PIN_SWDIO)
    STR r2, [r1, #0x24]            @ SIO_GPIO_OE_SET (ambos como saída)

    MOVS r2, #(1 << DOLOS_PIN_SWCLK)
    STR r2, [r1, #0x18]            @ SIO_GPIO_OUT_CLR (SWCLK LOW)

    MOVS r2, #(1 << DOLOS_PIN_SWDIO)
    STR r2, [r1, #0x14]            @ SIO_GPIO_OUT_SET (SWDIO HIGH)

    POP {r4, pc}
    .ltorg

@ Transmite 1 bit em SWDIO (~104 kHz @ 125 MHz); alvo amostra na subida de SWCLK
writebit:
    PUSH {r4, r5, lr}

    LDR r1, =0xD0000000
    MOVS r2, #(1 << DOLOS_PIN_SWCLK)
    MOVS r3, #(1 << DOLOS_PIN_SWDIO)

    @ Fase LOW
    STR r2, [r1, #0x18]            @ SIO_GPIO_OUT_CLR (SWCLK LOW)

    @ Cálculo branchless da máscara de SWDIO (assume r0 estritamente 0 ou 1)
    LSLS r4, r0, #DOLOS_PIN_SWDIO
    SUBS r5, r3, r4

    @ Atualiza SWDIO antes da borda de subida
    STR r4, [r1, #0x14]            @ SIO_GPIO_OUT_SET
    STR r5, [r1, #0x18]            @ SIO_GPIO_OUT_CLR

    @ Atraso (~4,8 us @ 125 MHz)
    MOVS r4, #200
1:  SUBS r4, r4, #1
    BNE 1b

    @ Fase HIGH
    STR r2, [r1, #0x14]            @ SIO_GPIO_OUT_SET (SWCLK HIGH)

    @ Atraso (~4,8 us @ 125 MHz)
    MOVS r4, #200
2:  SUBS r4, r4, #1
    BNE 2b

    @ Retorna SWCLK para LOW ao final do bit
    STR r2, [r1, #0x18]            @ SIO_GPIO_OUT_CLR

    POP {r4, r5, pc}
    .ltorg

@ Lê 1 bit de SWDIO antes da borda de subida de SWCLK (ADIv5 / CMSIS-DAP SW_DP.c)
readbit:
    PUSH {r4, lr}

    LDR r1, =0xD0000000
    MOVS r2, #(1 << DOLOS_PIN_SWCLK)
    MOVS r3, #(1 << DOLOS_PIN_SWDIO)

    @ Fase LOW
    STR r3, [r1, #0x28]            @ SIO_GPIO_OE_CLR (SWDIO como INPUT)
    STR r2, [r1, #0x18]            @ SIO_GPIO_OUT_CLR (SWCLK LOW)

    MOVS r4, #200
1:  SUBS r4, r4, #1
    BNE 1b

    @ Amostra o bit no fim da fase LOW (antes da borda de subida)
    LDR r0, [r1, #0x004]           @ SIO_GPIO_IN (lê a porta inteira)
    LSRS r0, r0, #DOLOS_PIN_SWDIO  @ Move SWDIO para o bit 0
    MOVS r4, #1
    ANDS r0, r0, r4                @ Isola o bit (0 ou 1)

    @ Fase HIGH (alvo atualiza para o próximo bit na subida de SWCLK)
    STR r2, [r1, #0x14]            @ SIO_GPIO_OUT_SET (SWCLK HIGH)

    MOVS r4, #200
2:  SUBS r4, r4, #1
    BNE 2b

    @ Retorna SWCLK para LOW
    STR r2, [r1, #0x18]            @ SIO_GPIO_OUT_CLR (SWCLK LOW)

    MOVS r4, #200
3:  SUBS r4, r4, #1
    BNE 3b

    POP {r4, pc}
    .ltorg

@ Turnaround host -> alvo (1 ciclo de clock com SWDIO em alta impedância)
turnaround_host_to_target:
    PUSH {r4, r5, lr}
    LDR  r1, =0xD0000000
    MOVS r2, #(1 << DOLOS_PIN_SWDIO)
    MOVS r4, #(1 << DOLOS_PIN_SWCLK)

    STR  r2, [r1, #0x28]           @ SIO_GPIO_OE_CLR (libera SWDIO antes do clock)

    STR  r4, [r1, #0x14]           @ SWCLK HIGH
    MOVS r5, #200
1:  SUBS r5, r5, #1
    BNE  1b

    STR  r4, [r1, #0x18]           @ SWCLK LOW
    MOVS r5, #200
2:  SUBS r5, r5, #1
    BNE  2b

    POP  {r4, r5, pc}
    .ltorg

@ Turnaround alvo -> host (1 ciclo de clock antes de reassumir SWDIO como saída)
turnaround_target_to_host:
    PUSH {r4, r5, lr}
    LDR  r1, =0xD0000000
    MOVS r2, #(1 << DOLOS_PIN_SWDIO)
    MOVS r4, #(1 << DOLOS_PIN_SWCLK)

    STR  r4, [r1, #0x14]           @ SWCLK HIGH (SWDIO ainda como entrada)
    MOVS r5, #200
1:  SUBS r5, r5, #1
    BNE  1b

    STR  r4, [r1, #0x18]           @ SWCLK LOW
    MOVS r5, #200
2:  SUBS r5, r5, #1
    BNE  2b

    STR  r2, [r1, #0x24]           @ SIO_GPIO_OE_SET (reassume SWDIO após o clock)

    POP  {r4, r5, pc}
    .ltorg

@ Line reset SWD: 64 ciclos em HIGH seguidos de 8 ciclos em LOW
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
