# Projeto Dolos: SWD Forensic Extractor

![Progresso](https://img.shields.io/badge/Progresso-Fase_4A_em_andamento-blue)
![Platform](https://img.shields.io/badge/Platform-RP2040-c51a4a?logo=raspberry-pi)
![Language](https://img.shields.io/badge/Language-C_%2B_ARM_Assembly-00599C?logo=c)
![Toolchain](https://img.shields.io/badge/Toolchain-arm--none--eabi--gcc-orange)
![License](https://img.shields.io/badge/License-MIT-green)

> Sonda forense bare-metal feita com RP2040 para comunicação SWD v2 (multidrop), controle de DAP/MEM-AP, parada dual-core e extração verificável da Flash externa de outro RP2040.

---

## Visão Geral

O **Dolos** transforma uma Raspberry Pi Pico (sonda) em uma ferramenta própria de comunicação SWD em baixo nível e extração de firmware, sem depender de OpenOCD, CMSIS-DAP ou `picotool`.

O objetivo final é extrair a Flash externa de um RP2040 alvo em modo somente leitura (**meta de 2 MB em menos de 60 s**), aplicando a trava *Safe-Read*, validação **SHA-256** no host e registro completo da sessão.

> **Estado atual:** as **Fases 0, 1, 2 e 3** estão concluídas e validadas em bancada. Na **Fase 4A** (branch `fase4`), estão validados em bancada os blocos **4A.1 a 4A.4** e os 6 itens de endurecimento contra alvo hostil: reset pelo Rescue DP (`HAD_PSM_RESTART=1`), `XIP_SSI` forçado do zero + leitura sem cache em `0x13000000`, aviso não bloqueante `DBG:FLASH_WARN`, congelamento dual-core sem retomada com `GP14` em Hi-Z, bloco de 1 KB (`DBG:BLK1K_OK/FAIL` em `119,4 ms`), e política `error_policy` + trava *Safe-Read* integradas na FSM com contenção Modelo A. Faltam o streaming completo dos 2 MB (**4A.5**), a verificação **SHA-256** e o teste contra um firmware deliberadamente hostil.

### Origem

O projeto nasceu como continuação dos estudos bare-metal no RP2040 sem abstrações de SDK (boot manual, clocks/PLL, GPIO via SIO e UART por MMIO direto):

→ **[Fase 0: Uart-baremetal-rp2040](https://github.com/StheffannyNAlves/Uart-baremetal-rp2040)**

---

## Roadmap e Status do Projeto

| Fase | Escopo | Status | Marco / Documentação |
| :--- | :--- | :--- | :--- |
| **Fase 0** | Estudo bare-metal no RP2040 (boot, clocks/PLL, GPIO via SIO, UART via MMIO) | ✅ Concluída | [`Uart-baremetal-rp2040`](https://github.com/StheffannyNAlves/Uart-baremetal-rp2040) |
| **Fase 1** | Base da sonda: build CMake + Ninja, TinyUSB CDC, FSM no Core 0, controle de `RUN` (`GP14`) e CI | ✅ Concluída | Tag `v0.1-fase1` |
| **Fase 2** | Camada física SWD em Assembly ARM (SIO), SWD v2 multidrop (`Dormant Wake` + `TARGETSEL`), separação Core 0/Core 1, leitura de `DPIDR/IDCODE` (`0x0BC12477`) e LCD 16x2 I2C via `HW-209` | ✅ Concluída (26/12/2026) | Tag `v0.2-fase2` · [Log Fase 2](docs/dolos_swd_debug_logphase2.md) |
| **Fase 3** | Navegação DAP (`DP ABORT`, `CTRL/STAT = 0xF0000000`), descoberta do `MEM-AP` (`IDR = 0x04770031`), leitura AHB (`CPUID`, BootROM) e `Halt`/`Resume` do Core 0 via `DHCSR` | ✅ Concluída (29/12/2026) | Tag `v0.3-fase3` · [Log Fase 3](docs/dolos_swd_debug_logphase3.md) |
| **Fase 4A** | **Passo 0** (PHY simétrico + CLI/LCD), **4A.1** (dual-core halt + `DLPIDR`), **4A.2** (`XIP_SSI` + leitura sem cache `0x13000000`), **4A.3** (blocos de 1 KB `DBG:BLK1K_OK/FAIL`), **4A.4** (*Safe-Read* + LUT `error_policy` + endurecimento Modelo A) e **4A.5** (double buffer + dump completo de 2 MB via USB) | 🔧 Em andamento (`4A.1` a `4A.4` e endurecimento validados em bancada; `4A.5` pendente) | Branch `fase4` · [Log Fase 4](docs/dolos_swd_debug_logphase4.md) |
| **Fase 4B** | Watchdog no Core 0 (`F003`), buffer circular de logs com abort em overflow e handshake/token de sessão USB | ⏳ Planejada | Spec Rev. 7 |
| **Fase 5 (5A/5B)** | Aumento de clock SWD (`>= 500 kHz`) com caracterização no osciloscópio Hantek 6022BL (`< 60 s` em 2 MB), SHA-256 (`verify_dump.py`), replay JSON e relatório PDF | ⏳ Planejada | Placeholders criados |

### O que já está validado em bancada

- Build com `arm-none-eabi-gcc` e CI (`Build Firmware`, `Lint C (clang-format)` e `Host Unit Tests (C)` rodando `tests/test_error_policy.c`), com flag opcional `-DDOLOS_LCD_DEMO=ON` para pausas legíveis no LCD durante gravações
- Comunicação USB CDC (TinyUSB) com dreno de TX (`transport_send_event()`) e bloqueio forense de `CMD_HOLD` / `CMD_RELEASE` (`C003`); pino `RUN` (`GP14`) mantido em Hi-Z sem pulls internos (operando com pull-up externo de `10 kΩ` entre `3V3(OUT)` e `RUN` + `1 kΩ` série)
- Camada física SWD em Assembly ARM Cortex-M0+ (`swd_phy.S`) via SIO (~104 kHz com `SWD_HALF_PERIOD = 200`), `readbit` com 2 loops (sem o 3o loop redundante) e `turnaround_host_to_target` / `turnaround_target_to_host` simétricos (`LOW -> HIGH -> LOW`)
- Reset via Rescue DP (`TARGETSEL = 0xF1002927`, `DPIDR = 0x10212927` registrado sem travar fluxo), leitura de `CHIP_RESET = 0x00100000 (HAD_PSM_RESTART = 1)` em `MEM_PROBE`, entrada SWD v2 (`line_reset -> Dormant Wake -> line_reset -> TARGETSEL`), leitura de `DPIDR = 0x0BC12477`, `swd_clear_errors()`, retorno tipado `swd_status_t` e retries em `ACK=WAIT` (validado em `blink.uf2`, `BOOTSEL` e PulseView com `RUN` plano em `HIGH`)
- Energização do DAP (`CTRL/STAT = 0xF0000000`), descoberta do `AHB-AP` (`AP IDR = 0x04770031`) e leituras AHB (`CPUID = 0x410CC601` e `BootROM @ 0x00000010 = 0x0301754D`)
- Troca de instância SWD (`swd_select_target()`), confirmação de `DLPIDR` via `DPBANKSEL = 3` (`Core 1 = 0x10000001` e `Core 0 = 0x00000001`) e congelamento dual-core via `DHCSR = 0x03030003` (`S_HALT = 1`) sem retomada dos núcleos (`RESUME_CORE` e `target_reset_high()` removidos; sessão fecha com `DBG:SESSION_OK` em `0,87 s` e o LED do `blink.uf2` permanece apagado)
- Reconfiguração forçada de `XIP_SSI` do zero (`mode=FORCED`: reset de `IO_QSPI`/`PADS_QSPI`, `exit_xip` com `OD|PDE -> OD|PUE`, pull-ups em `SD2`/`SD3`, `0xFF, 0xFF`, `0xAB` + `100 us`, `SER = 1`, `XIP_CTRL` flush) e leitura da Flash via alias sem cache `0x13000000` (`Boot2 w0 = 0x4B32B500`, `CRC32 = 0x7A4EB274`, `MSP = 0x20042000` e `Reset_Handler = 0x1000020B`), com `DBG:FLASH_WARN` não bloqueante validado em Flash apagada (`0xFFFFFFFF`) e `blink.uf2`
- Leitura em blocos de 1 KB (`swd_mem_read_block()` em `0x13000000` com `AP CSW = 0x23000012`, pipeline `DRW` em 258 pacotes e guarda `0x400`) protegida por `safe_ipc_read_block()`, gravando em `dolos_dump_buf[2][256]` via `CMD_CORE1_READ_BLOCK (0x8888)` com `__dmb()`: **`119,1 ms` a `119,4 ms` por 1 KB (`8,4 KB/s`, `match=OK`)**, tokens padronizados `DBG:BLK1K_OK` / `DBG:BLK1K_FAIL` (validados no caminho nominal e em mismatch forçado)
- Política de erros (`error_policy.c`, LUT `const` v1.0.0 com 22 códigos, `sev`/`act` em string em `DBG:ERR` e fallback `F005`) e trava *Safe-Read* (`probe_state.h` com `fsm_state` unificado exigindo `target_contained && core0_halted && core1_halted && xip_ready`, e contenção Modelo A estrito com `DBG:TARGET_UNCONTAINED` sem puxar `RUN` para `LOW`) validadas no host Linux (`gcc`) e na bancada (sessões consecutivas `0,87 s`, falha pré-contenção `S004` em `0,10 s` e recuperação pós-`ABORT` em `0,87 s` sem reiniciar a sonda)
- Display LCD 16x2 I2C (`PCF8574T` @ `0x27`) via conversor `HW-209` com 7 ícones CGRAM (slots 1 a 7), cache anti-flicker e barra de progresso (`lcd_set_progress()`)

---

## Arquitetura do Sistema

A sonda separa o **Core 1** (barramento SWD sem chamadas USB ou I2C) e o **Core 0** (FSM, USB CDC, política de erros e display). Os dois núcleos trocam comandos curtos pela **FIFO de hardware** (`include/opcodes/ipc_opcodes.h`) e passam blocos de 1 KB pela **SRAM compartilhada** (`dolos_dump_buf[2][256]`) com barreira `__dmb()`. No diagrama abaixo, ✅ indica o que já roda em bancada e ⏳ o que ainda entra nas próximas etapas.

```mermaid
flowchart TD
    subgraph SONDA["Sonda RP2040 (Projeto Dolos)"]
        direction LR

        subgraph CORE1["Core 1 (Dominio SWD)"]
            direction TB
            PHY["SWD PHY (Assembly ARM / SIO) ✅"]
            PROT["SWD v2 / DAP / MEM-AP / DLPIDR / TAR Auto-Inc ✅"]
            PHY ==>|"SIO 1 ciclo"| PROT
        end

        subgraph MEM["SRAM Compartilhada"]
            BUF["dolos_dump_buf[2][256] (2 x 1 KB) ✅"]
        end

        subgraph CORE0["Core 0 (Controle e I/O)"]
            direction TB
            FSM["FSM + Rescue DP + XIP_SSI + LCD I2C ✅"]
            USB["TinyUSB CDC (dreno TX ✅ / framing 2 MB ⏳)"]
            POL["LUT error_policy + Safe-Read (PC + FSM ✅)"]

            FSM <--> USB
            POL <--> FSM
        end

        FIFO["FIFO Inter-core (SIO Hardware) ✅"]

        PROT <===|"Opcodes e status"| FIFO
        FIFO <===|"Helpers IPC"| FSM
        PROT ==>|"Blocos 1 KB + __dmb()"| BUF
        BUF -.->|"Streaming CRC-32 (4A.5)"| USB
    end

    ALVO["Alvo RP2040 (Pico H): Core 0 / Core 1 / XIP_SSI / Flash 2 MB"]
    HOST["Host PC (Python): dolos_host.py ✅ | recv_dump.py e verify_dump.py ⏳"]

    PROT ===|"SWCLK / SWDIO"| ALVO
    FSM -.->|"GP14 Hi-Z (10k pull-up no RUN)"| ALVO
    USB <==>|"USB CDC"| HOST
```

### Decisões de Design

- **Bit-banging em Assembly ARM via SIO (`0xD0000000`) *(Implementado)*:** dá controle direto sobre cada transição de `SWCLK`, `SWDIO` e `OE` (~104 kHz a 125 MHz), com amostragem no fim da fase `LOW` antes da borda de subida e turnarounds simétricos.
- **Separação Dual-Core (Core 1 vs. Core 0) *(Implementado)*:** mantém o TinyUSB (single-core em bare-metal) e o I2C do LCD presos ao Core 0, deixando o Core 1 livre de pausas no meio das rajadas SWD.
- **FIFO para controle + SRAM para dados *(Implementado)*:** a FIFO de hardware do RP2040 só guarda 8 palavras (32 bytes), então ela carrega apenas opcodes, endereços e status, enquanto os blocos de 1 KB da Flash vão direto para `dolos_dump_buf[2][256]` na SRAM.
- **Reset via Rescue DP e `GP14` em Hi-Z *(Implementado)*:** aciona `TARGETSEL = 0xF1002927` (Datasheet §2.3.4.2) para a BootROM parar antes de executar a Flash, mantendo `GP14` em `GPIO_IN` sem pulls internos (com pull-up externo de `10 kΩ` em `RUN`), `CMD_HOLD`/`CMD_RELEASE` bloqueados com `C003` e sem retomada dos núcleos.
- **Política de erros via LUT (`error_policy`) *(Integrada na FSM e validada no host/bancada)*:** tabela `const` em Flash (v1.0.0) para mapear códigos em `ACTION_RETRY`, `ACTION_ABORT` e `ACTION_FATAL_HALT`, com fallback determinístico `F005`, `DBG:ERR` com `sev`/`act` em string e contenção Modelo A estrito (`contain_target_on_error()` nunca puxa `RUN` para `LOW`, emitindo `DBG:TARGET_UNCONTAINED` quando `!target_contained`).
- **Trava *Safe-Read* (`probe_state.h`) *(Integrada na FSM e validada no host/bancada)*:** encapsulada em `safe_ipc_read_block()`, só libera leitura em bloco depois de confirmar alvo contido via Rescue DP, Core 0 parado, Core 1 parado e `XIP_SSI` pronto (disparando `ERR_F001` em caso de violação).

---

## Estrutura do Repositório

```text
swd-forensic-extractor/
├── .github/workflows/ci.yml        # CI: build do firmware (arm-none-eabi-gcc), lint clang-format e testes unitários C
├── CMakeLists.txt                  # Build CMake + Pico SDK + TinyUSB + flag DOLOS_LCD_DEMO
├── docs/
│   ├── especificacao_tecnica.md    # Especificação Técnica completa (Rev. 7, Fases 0 a 5)
│   ├── Projeto_Dolos_Especificacao_Tecnica_Rev7.pdf # Versão PDF A4 da Rev. 7
│   ├── dolos_swd_debug_logphase2.md # Diário de depuração e validação da Fase 2
│   ├── dolos_swd_debug_logphase3.md # Log de implementação e validação da Fase 3
│   ├── dolos_swd_debug_logphase4.md # Log de otimização do PHY e progresso da Fase 4
│   └── assets/
│       ├── phase2/                 # Capturas da Fase 2 (PulseView @ 12 MHz)
│       ├── phase3/                 # Capturas da Fase 3 (PulseView @ 4 MHz / 500 ms)
│       └── phase4/                 # Capturas da Fase 4 (PulseView @ 4 MHz / 1 MHz)
├── include/
│   ├── app/
│   │   ├── app.h                   # Interface de aplicação
│   │   ├── dump_buffer.h           # Buffer compartilhado em SRAM (2 x 256 words)
│   │   ├── error_policy.h          # Contratos, códigos e hooks da LUT de erros
│   │   └── probe_state.h           # FSM unificada, estado da sessão e trava Safe-Read
│   ├── core0/core0_tasks.h         # FSM e loop principal do Core 0
│   ├── core1/core1_tasks.h         # Loop SWD dedicado do Core 1
│   ├── display/lcd.h               # Driver do LCD 16x2 I2C com ícones CGRAM e barra de progresso
│   ├── opcodes/ipc_opcodes.h       # Opcodes da FIFO inter-core (Core 0 <-> Core 1)
│   ├── platform/                   # Definições de pinos (board_config.h) e init
│   ├── swd/                        # Interfaces swd_phy.h e swd_proto.h
│   ├── target/
│   │   ├── regs.h                  # Endereços RP2040 (RESETS, IO_QSPI, PADS_QSPI, XIP_CTRL, XIP_SSI, CHIP_RESET, Flash)
│   │   └── target_ctrl.h           # Controle do pino RUN (Hi-Z na Fase 4)
│   └── transport/
│       ├── tusb_config.h           # Configuração TinyUSB CDC
│       ├── usb_transport.h         # Transporte USB CDC ativo
│       └── usb_protocol.h          # [Placeholder, Fase 4A.5] Protocolo binário de dump
├── src/
│   ├── main.c                      # Entrada, boot dual-core e loop principal
│   ├── app/
│   │   ├── app.c                   # Entrada da aplicação
│   │   └── error_policy.c          # LUT const em Flash e fallback fatal determinístico
│   ├── core0/core0_tasks.c         # FSM, helpers IPC, XIP_SSI, comandos USB e telas do LCD
│   ├── core1/core1_tasks.c         # Execução isolada de SWD/DAP/MEM-AP/DLPIDR e leitura em bloco
│   ├── display/lcd.c               # Driver HD44780 sobre I2C (PCF8574T @ 0x27) com cache anti-flicker
│   ├── platform/platform_init.c    # Inicialização de GPIOs, clocks e periféricos
│   ├── swd/
│   │   ├── swd_phy.S               # Camada física SWD em Assembly Cortex-M0+ (SIO)
│   │   └── swd_proto.c             # SWD v2, TARGETSEL, DLPIDR, DAP, MEM-AP e leitura 1 KB em pipeline
│   ├── target/target_ctrl.c        # Configuração de GP14 em Hi-Z (sem retomada em HIGH) e LED da sonda
│   └── transport/
│       ├── usb_descriptors.c       # Descritores USB CDC
│       ├── usb_transport.c         # Envio com dreno TX (100 ms) e recepção TinyUSB (Core 0)
│       └── usb_protocol.c          # [Placeholder, Fase 4A.5] Framing de dump
├── tests/
│   └── test_error_policy.c         # Testes unitários no host Linux (22 entradas LUT + fallbacks + Safe-Read)
└── tools/
    ├── teste_run_dolos.py          # [Legado Fase 1/2] Teste antigo do pino RUN (CMD_HOLD/RELEASE bloqueados com C003 na Fase 4)
    ├── dolos_host.py               # CLI host com decodificação em tempo real, timestamps e resumo
    ├── recv_dump.py                # [Placeholder, Fase 4A.5] Recepção do stream binário da Flash
    └── verify_dump.py              # [Placeholder, Fase 5] Verificação SHA-256 e integridade
```

---

## Hardware e Ligações

### Componentes

- 2x Raspberry Pi Pico (sonda RP2040 + alvo Pico H com conector debug JST-SH)
- 1x Resistor **330 Ω** (série em `SWDIO`)
- 1x Resistor **1 kΩ** (série em `RUN`)
- 1x Resistor **10 kΩ** (pull-up entre `3V3(OUT)` e `RUN` do alvo)
- Cabo JST-SH 3 vias (1,00 mm)
- Display LCD 16x2 com mochila I2C **`PCF8574T`** (endereço `0x27`, jumpers `A0/A1/A2` abertos)
- Conversor de nível lógico bidirecional **`HW-209`** (8 canais MOSFET BSS138, lados `VCCA` e `VCCB`)
- Analisador lógico (Cypress FX2 / PulseView) e osciloscópio (Hantek 6022BL para Fase 5)

### Ligação Sonda -> Alvo

Com a Pico H alvo vista de cima e a porta USB no topo, o conector JST-SH de 3 vias tem **Esquerda = `SWCLK` · Meio = `GND` · Direita = `SWDIO`**. Alimentando as duas placas por portas USB separadas, **não ligue `VBUS` nem `3V3` entre elas**: conecte apenas o `GND` comum e os sinais abaixo:

| Sinal | GPIO Sonda | Pino físico Sonda | Componente | Pino Alvo | Função |
| :--- | :--- | ---: | :--- | :--- | :--- |
| **SWCLK** | `GP2` | Pino 4 | Direto (JST-SH Pino 1) | `SWCLK` | Clock SWD (sempre saída) |
| **SWDIO** | `GP3` | Pino 5 | Resistor **330 Ω** série (JST-SH Pino 3) | `SWDIO` | Dados bidirecionais |
| **RESET** | `GP14` | Pino 19 | Resistor **1 kΩ** série + pull-up **10 kΩ** (`3V3(OUT)` -> `RUN` no alvo) | `RUN` (Pino 30) | Mantido em Hi-Z na Fase 4 (reset feito pelo Rescue DP) |
| **GND** | `GND` | Pino 3 (ou 8/18/38) | Direto (JST-SH Pino 2) | `GND` | Referência comum (obrigatório) |

### Display LCD 16x2 I2C via Conversor `HW-209` (`3,3 V <-> 5 V`)

O módulo `HW-209` (8 canais com MOSFETs BSS138, sem pino `OE`) protege os GPIOs de `3,3 V` da sonda contra os pull-ups de `5 V` da mochila `PCF8574T`, ligando `A0 <-> B0` e `A1 <-> B1`.

| Lado A (`3,3 V`, Sonda RP2040) | Ligação | Lado B (`5 V`, LCD `PCF8574T` @ `0x27`) |
| :--- | :---: | :--- |
| **`VCCA`** <- `3V3(OUT)` (Pino 36) | Alimentação | **`VCCB`** <- `VBUS` (`5 V`, Pino 40) + `VCC` do LCD |
| **`GND`** <- `GND` (Pino 8) | Comum | **`GND`** <- `GND` comum + `GND` do LCD |
| **`A0`** <-> `GP4` (`SDA`, Pino 6) | <-> | **`B0`** <-> `SDA` do LCD |
| **`A1`** <-> `GP5` (`SCL`, Pino 7) | <-> | **`B1`** <-> `SCL` do LCD |

**Telas exibidas no display (`src/core0/core0_tasks.c`, `i2c0` @ `100 kHz`, com ícones CGRAM e cache anti-flicker):**

1. Boot: `DOLOS v0.4` / `BOOTING PROBE...`
2. Espera por comando: `DOLOS READY` / `AWAITING HOST...`
3. Reset pelo Rescue DP: `RESCUE DP` / `PSM RESET...`
4. Entrada SWD v2: `SWD v2 WAKE` / `DORMANT -> SWD`
5. Leitura de `DPIDR`: `DPIDR VALID` / `ID: 0x0BC12477`
6. Energização do DAP: `DAP POWER ON` / `STAT: 0xF0000000`
7. Sonda `MEM-AP` e leitura AHB: `AHB-AP READY` / `CPU: 0x410CC601`
8. Congelamento dual-core: `DUAL HALT OK` / `C0+C1 S_HALT=1`
9. `XIP_SSI` e leitura da Flash (1 KB): `XIP FLASH CHK` / `PROBING SSI...`
10. Fim da sessão (alvo contido): `TARGET HALTED` / `SESSION COMPLETE`
11. Erro / Contenção: exibe título e detalhe da política de erro (ou `<COD> TARGET` / `UNCONTAINED` quando `!target_contained`)

---

## Como Compilar e Testar

### Requisitos

| Ferramenta | Versão / Observação |
| :--- | :--- |
| `arm-none-eabi-gcc` | >= 13.2 |
| `gcc` (nativo do host) | para rodar os testes unitários em `tests/` |
| CMake + Ninja | CMake >= 3.13 |
| [Pico SDK](https://github.com/raspberrypi/pico-sdk) | submódulo em `lib/pico-sdk` ou `PICO_SDK_PATH` |
| Python 3 + `pyserial` | scripts de host em `tools/` |

### Build do firmware

```bash
git clone --recurse-submodules https://github.com/StheffannyNAlves/swd-forensic-extractor.git
cd swd-forensic-extractor

# Modo bancada (sem pausas extras no LCD, ideal para capturas no PulseView)
cmake -S . -B build -G Ninja -DPICO_BOARD=pico -DDOLOS_LCD_DEMO=OFF
cmake --build build

# Modo demo (pausa de 1,2 s por tela validada para gravação de vídeo no LCD)
cmake -S . -B build -G Ninja -DPICO_BOARD=pico -DDOLOS_LCD_DEMO=ON
cmake --build build
```

Para gravar na sonda: segure `BOOTSEL` ao conectar a Pico sonda na USB e copie `build/dolos.uf2` para a unidade `RPI-RP2`.

### Testes no PC e validação em bancada

```bash
# 1. Rodar testes unitários da LUT de erros e trava Safe-Read (sem hardware)
gcc -Wall -Wextra -Werror -std=c11 -Iinclude tests/test_error_policy.c src/app/error_policy.c -o /tmp/test_error_policy && /tmp/test_error_policy

# 2. Executar sessão completa (Rescue DP, SWD v2, DAP, MEM-AP + CHIP_RESET, Dual Halt + DLPIDR, XIP_SSI, leitura em 0x13000000, Safe-Read, bloco 1 KB e DBG:SESSION_OK sem retomada)
python3 tools/dolos_host.py

# Opcional: saída crua sem formatação ANSI
python3 tools/dolos_host.py --raw
```

---

## Evidências de Bancada e Documentação Técnica

### Fase 4 (Passo 0): `MEM_PROBE` completo após otimização do `readbit()` (PulseView @ 4 MHz / 2 M samples)

![MEM_PROBE com 11 pacotes decodificados no PulseView](docs/assets/phase4/04-mem-probe-all-11-packets.png)

*Sequência `MEM_PROBE` otimizada em ~5,5 ms (`+197,9 ms` a `+203,4 ms`): `AP IDR = 0x04770031`, `AP CSW = 0x23000002`, `CPUID = 0x410CC601` e `BootROM = 0x0301754D`.*

### Fase 3: Congelamento do Core 0 via `DHCSR` (PulseView @ 4 MHz / 2 M samples)

![Halt do Core 0 via DHCSR no PulseView](docs/assets/phase3/05-core0-halt-dhcsr.png)

*Transação `HALT_CORE` (`+249,9 ms` a `+252,8 ms`): `W TAR = 0xe000edf0` -> `W DRW = 0xa05f0003` (`DBGKEY | C_DEBUGEN | C_HALT`) -> `W TAR = 0xe000edf0` -> `R DRW = 0x00000000` (posted) -> `R RDBUFF = 0x03030003` (`S_HALT = 1`).*

### Fase 2: Leitura SWD limpa sem pausas de TinyUSB (PulseView @ 12 MHz)

![Leitura SWD limpa sem pausas de TinyUSB](docs/assets/phase2/06-idcode-clean-no-usb-stalls.png)

*Transação `IDCODE -> OK -> 0x0bc12477` (`CH0 = SWCLK`, `CH1 = SWDIO` lado do alvo após `330 Ω`, `CH2 = RUN` após `1 kΩ`) com `SWCLK` contínuo após tirar o TinyUSB do Core 1 e `RUN` estável em `HIGH`.*

→ **Log da Fase 4:** [`docs/dolos_swd_debug_logphase4.md`](docs/dolos_swd_debug_logphase4.md) (otimização do `swd_phy.S`, comparativo de tempos no PulseView e capturas em `docs/assets/phase4/`).

→ **Log da Fase 3:** [`docs/dolos_swd_debug_logphase3.md`](docs/dolos_swd_debug_logphase3.md) (retornos `swd_status_t`, DAP power-up, `AHB-AP`, leituras AHB, `Halt`/`Resume` do Core 0, correção do deadlock na FIFO, dreno TX USB CDC e capturas em `docs/assets/phase3/`).

→ **Log da Fase 2:** [`docs/dolos_swd_debug_logphase2.md`](docs/dolos_swd_debug_logphase2.md) (diário dos 11 problemas isolados na bancada, SWD v2 com `Dormant Wake` e `TARGETSEL`, e capturas em `docs/assets/phase2/`).

→ **Especificação Técnica (Rev. 7):** [`docs/especificacao_tecnica.md`](docs/especificacao_tecnica.md) ([versão PDF](docs/Projeto_Dolos_Especificacao_Tecnica_Rev7.pdf)) com arquitetura dual-core, protocolo SWD v2, orçamento de throughput (`< 60 s`), tabela de 64 códigos e política de erros (LUT).

---

## Referências

- [RP2040 Datasheet](https://datasheets.raspberrypi.com/rp2040/rp2040-datasheet.pdf): seções 2.3.1 (SIO), 2.3.4 (Debug / SWD Multidrop), 2.14 (Resets), 2.6.3 (XIP) e 4.7 (Watchdog)
- [ARM ADIv5 Architecture Specification (IHI 0031)](https://developer.arm.com/documentation/ihi0031/latest): seções B4.3 (SW-DP / TARGETSEL), B5.3 (Dormant Operation) e MEM-AP (CSW/TAR/DRW)
- [ARMv6-M Architecture Reference Manual (DDI 0419)](https://developer.arm.com/documentation/ddi0419/latest): DHCSR e Cortex-M0+
- [TinyUSB](https://docs.tinyusb.org/): stack USB CDC

---

*Desenvolvido por [Stheffanny N. Alves](https://github.com/StheffannyNAlves)*
