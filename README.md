# Projeto Dolos — SWD Forensic Extractor

![Progresso](https://img.shields.io/badge/Progresso-Fase_3_de_5_Validada-brightgreen)
![Platform](https://img.shields.io/badge/Platform-RP2040-c51a4a?logo=raspberry-pi)
![Language](https://img.shields.io/badge/Language-C_%2B_ARM_Assembly-00599C?logo=c)
![Toolchain](https://img.shields.io/badge/Toolchain-arm--none--eabi--gcc-orange)
![License](https://img.shields.io/badge/License-MIT-green)

> Sonda forense bare-metal baseada em RP2040 para comunicação SWD v2 (multidrop), controle DAP/MEM-AP e futura aquisição verificável da memória Flash externa de outro RP2040.

---

## Visão Geral

O **Dolos** transforma uma Raspberry Pi Pico (sonda) em uma ferramenta própria de comunicação SWD de baixo nível e aquisição forense de firmware — sem depender de depuradores convencionais como OpenOCD, CMSIS-DAP ou `picotool`.

O objetivo completo do projeto é realizar a extração read-only e auditável da memória Flash externa de um RP2040 alvo (**meta de até 2 MB em menos de 60 s**), aplicando política explícita de não modificação (*Safe-Read*), verificação criptográfica **SHA-256** no host e relatório estruturado de sessão.

> **Estado atual:** as **Fases 0, 1, 2 e 3** estão concluídas e validadas em hardware real (SWD v2 em Assembly ARM, `DPIDR/IDCODE = 0x0BC12477`, energização do DAP, descoberta do `MEM-AP`, leitura AHB e `Halt`/`Resume` do Core 0 via `DHCSR`). As **Fases 4A/4B e 5A/5B** (congelamento dual-core, aquisição QSPI/*Safe-Read*/LUT e pipeline forense no host) estão **planejadas** e ainda não implementadas.

### Origem

O projeto dá continuidade à baseline bare-metal onde o RP2040 foi controlado sem abstrações de SDK (boot manual, árvore de clocks/PLL, GPIO via SIO e UART via MMIO direto):

→ **[Fase 0: Uart-baremetal-rp2040](https://github.com/StheffannyNAlves/Uart-baremetal-rp2040)**

---

## Roadmap e Status do Projeto

| Fase | Escopo | Status | Marco / Documentação |
| :--- | :--- | :--- | :--- |
| **Fase 0** | Baseline bare-metal no RP2040 (boot, clocks/PLL, GPIO via SIO, UART via MMIO) | ✅ Concluída | [`Uart-baremetal-rp2040`](https://github.com/StheffannyNAlves/Uart-baremetal-rp2040) |
| **Fase 1** | Fundação da sonda: build CMake + Ninja, TinyUSB CDC, FSM no Core 0, controle de `RUN` (`GP14`) e CI | ✅ Concluída | Tag `v0.1-fase1` |
| **Fase 2** | Camada física SWD em Assembly ARM (SIO), SWD v2 multidrop (`Dormant Wake` + `TARGETSEL`), isolamento Core 0/Core 1, leitura repetível de `DPIDR/IDCODE` (`0x0BC12477`) e LCD 16×2 I²C via `HW-209` | ✅ Concluída (26/12/2026) | Tag `v0.2-fase2` · [Log Fase 2](docs/dolos_swd_debug_logphase2.md) |
| **Fase 3** | Navegação DAP (`DP ABORT`, `CTRL/STAT = 0xF0000000`), descoberta do `MEM-AP` (`IDR = 0x04770031`), leitura AHB (`CPUID`, BootROM) e `Halt`/`Resume` do Core 0 via `DHCSR` | ✅ Concluída (29/12/2026) | Tag `v0.3-fase3` · [Log Fase 3](docs/dolos_swd_debug_logphase3.md) |
| **Fase 4 (4A/4B)** | **4A:** congelamento do Core 1 (`0x11002927`), inicialização SSI/XIP e dump da Flash QSPI (2 MB) com auto-incremento de `TAR`. **4B:** política *Safe-Read*, LUT de erros (`error_policy`) e Watchdog | ⏳ Planejada | Próxima etapa (Spec Rev. 7) |
| **Fase 5 (5A/5B)** | **5A:** pipeline no host (`recv_dump.py`, `verify_dump.py`), streaming binário e validação SHA-256 vs. `picotool`. **5B:** bancada com osciloscópio Hantek, replay JSON e relatório auditável | ⏳ Planejada | Placeholders criados |

### O que já está validado em bancada

- Build reproduzível com `arm-none-eabi-gcc` e CI verde (`Build Firmware` + `Lint C` via `clang-format`)
- Comunicação USB CDC (TinyUSB) com laço de dreno de TX em rajada (`transport_send_event()`) e controle isolado do pino `RUN` do alvo (`GP14` + `tools/teste_run_dolos.py`)
- Camada física SWD em Assembly ARM Cortex-M0+ (`swd_phy_init`, `writebit`, `readbit` pré-borda, `turnaround_*`, `line_reset`) operando via SIO (~104 kHz @ 125 MHz)
- Sequência SWD v2 multidrop validada bit a bit no PulseView @ 12 MHz (`line_reset → Dormant Wake → line_reset → TARGETSEL 0x01002927`)
- Leitura repetível de `ACK=1 (OK)` e `DPIDR / IDCODE = 0x0BC12477`, com retorno tipado `swd_status_t`, retries em `ACK=WAIT` e Core 1 isolado do TinyUSB
- Energização do DAP (`DP ABORT = 0x0000001E`, `CTRL/STAT = 0xF0000000`) e descoberta do `AHB-AP` (`AP IDR = 0x04770031`)
- Leituras AHB read-only de 32 bits em endereços mapeados (`CPUID = 0x410CC601` e `BootROM @ 0x00000010 = 0x0301754D`)
- Congelamento e retomada controlada do Core 0 via `DHCSR` (`0xE000EDF0`: `Halt` confirmado com `DHCSR = 0x03030003` por 5 s e `Resume` limpo com `DHCSR = 0x01040000`)
- Display LCD 16×2 I²C (`PCF8574T` @ `0x27`) integrado via conversor `HW-209` (`3,3 V ↔ 5 V`) exibindo os estados da FSM em tempo real

---

## Arquitetura do Sistema

A arquitetura separa **Core 1** (tempo crítico / barramento SWD sem chamadas USB) e **Core 0** (FSM, I/O, USB CDC e display), comunicando-se pela **FIFO de hardware inter-core** (`include/opcodes/ipc_opcodes.h`). No diagrama abaixo, os blocos marcados com ✅ estão implementados/validados em bancada; os blocos com ⏳ fazem parte das Fases 4–5.

```mermaid
flowchart TD
    subgraph SONDA["Sonda RP2040 (Projeto Dolos)"]
        direction LR

        subgraph CORE1["Core 1 — Domínio SWD"]
            direction TB
            PHY["SWD PHY (Assembly ARM / SIO) — ✅"]
            PROT["Protocolo SWD v2 / DAP / MEM-AP / DHCSR — ✅"]
            QSPI["Aquisição QSPI / Flash e Core 1 (Fase 4A) — ⏳"]

            PHY ==>|"SIO 1 ciclo"| PROT
            PROT -.-> QSPI
        end

        subgraph CORE0["Core 0 — Controle e I/O"]
            direction TB
            FSM["FSM + Controle RUN (GP14) + LCD I2C — ✅"]
            USB["TinyUSB CDC com dreno TX (Pico SDK) — ✅"]
            POL["LUT de Erros / Safe-Read (Fase 4B) — ⏳"]

            FSM <--> USB
            POL -.-> FSM
        end

        FIFO["FIFO Inter-core (SIO Hardware) — ✅"]

        PROT <===|"Opcodes / Respostas"| FIFO
        FIFO <===|"IPC Síncrono"| FSM
    end

    ALVO["Alvo RP2040 (Pico H) — SWD / DAP / Flash QSPI"]
    HOST["Host PC (Python): dolos_host.py e teste_run_dolos.py (✅) | recv_dump.py / verify_dump.py / Relatório (⏳)"]

    PROT ===|"SWCLK / SWDIO"| ALVO
    FSM ---|"GP14 -> RUN"| ALVO
    USB <==>|"USB CDC"| HOST
```

### Decisões de Design

- **Bit-banging em Assembly ARM via SIO (`0xD0000000`) *(Implementado)*:** garante controle explícito e determinístico sobre cada transição de `SWCLK`, `SWDIO` e `OE` (~104 kHz @ 125 MHz), com amostragem no fim da fase `LOW` antes da borda de subida (alinhada ao ARM ADIv5 / CMSIS-DAP).
- **Isolamento Dual-Core (Core 1 vs. Core 0) *(Implementado)*:** restringe o TinyUSB (single-core em bare-metal) exclusivamente ao Core 0, eliminando concorrência e pausas de USB no meio das transações SWD no Core 1.
- **Controle dedicado do pino `RUN` (`GP14`) *(Implementado)*:** assegura reset determinístico antes da entrada SWD v2 e serve como *safety net* para liberação segura do alvo.
- **Política de erros via LUT (`error_policy`) *(Planejada — Fase 4B)*:** tabela estática para classificar falhas em `ACTION_RETRY`, `ACTION_ABORT` e `ACTION_FATAL_HALT` (com liberação de `RUN` em `HIGH`).
- **Política de integridade *Safe-Read* *(Planejada — Fase 4B)*:** bloqueio de escritas após a configuração mínima de leitura QSPI/XIP para preservar o estado original da memória do alvo durante a aquisição.

---

## Estrutura do Repositório

```text
swd-forensic-extractor/
├── .github/workflows/ci.yml        # CI: build do firmware (arm-none-eabi-gcc) e lint clang-format
├── CMakeLists.txt                  # Build CMake + Pico SDK + TinyUSB
├── docs/
│   ├── especificacao_tecnica.md    # Especificação Técnica completa (Rev. 7 — Fases 0 a 5)
│   ├── Projeto_Dolos_Especificacao_Tecnica_Rev7.pdf # Versão PDF A4 da Especificação Técnica Rev. 7
│   ├── dolos_swd_debug_logphase2.md # Diário completo de depuração e validação da Fase 2
│   ├── dolos_swd_debug_logphase3.md # Log de implementação, fixes e validação da Fase 3
│   └── assets/
│       ├── phase2/                 # Capturas curadas da Fase 2 (PulseView @ 12 MHz)
│       └── phase3/                 # Capturas curadas da Fase 3 (PulseView @ 4 MHz / 500 ms)
├── include/
│   ├── app/
│   │   ├── app.h                   # Interface de aplicação
│   │   └── probe_state.h           # [Placeholder — Fase 4] Estados estendidos da sonda
│   ├── core0/core0_tasks.h         # FSM e loop principal do Core 0
│   ├── core1/core1_tasks.h         # Loop SWD dedicado do Core 1
│   ├── display/lcd.h               # Driver do LCD 16×2 I²C (PCF8574T)
│   ├── opcodes/ipc_opcodes.h       # Opcodes da FIFO inter-core (Core 0 ↔ Core 1)
│   ├── platform/                   # Definições de pinos (board_config.h) e init
│   ├── swd/                        # Interfaces swd_phy.h e swd_proto.h
│   ├── target/target_ctrl.h        # Controle físico do pino RUN
│   └── transport/
│       ├── tusb_config.h           # Configuração TinyUSB CDC
│       ├── usb_transport.h         # Transporte USB CDC ativo
│       └── usb_protocol.h          # [Placeholder — Fases 4–5] Protocolo binário de dump
├── src/
│   ├── main.c                      # Entrada, boot dual-core e loop principal
│   ├── app/app.c                   # Orquestração SWD
│   ├── core0/core0_tasks.c         # FSM, comandos USB, reset do alvo e estados do LCD
│   ├── core1/core1_tasks.c         # Execução isolada dos comandos SWD/DAP/MEM-AP via FIFO
│   ├── display/lcd.c               # Driver HD44780 sobre I²C (PCF8574T @ 0x27)
│   ├── platform/platform_init.c    # Inicialização de GPIOs, clocks e periféricos
│   ├── swd/
│   │   ├── swd_phy.S               # Camada física SWD em Assembly Cortex-M0+ (SIO)
│   │   └── swd_proto.c             # SWD v2, DAP power-up, MEM-AP (IDR/CSW) e R/W AHB
│   ├── target/target_ctrl.c        # Controle de nível lógico do pino RUN (GP14)
│   └── transport/
│       ├── usb_descriptors.c       # Descritores USB CDC
│       ├── usb_transport.c         # Envio com dreno TX (100 ms) e recepção TinyUSB (Core 0)
│       └── usb_protocol.c          # [Placeholder — Fases 4–5] Framing de dump
└── tools/
    ├── teste_run_dolos.py          # Teste isolado do pino RUN (HOLD ~0 V / RELEASE ~3,3 V)
    ├── dolos_host.py               # Cliente host atual: SWD v2, IDCODE, DAP/MEM-AP e Halt/Resume
    ├── recv_dump.py                # [Placeholder — Fase 5] Recepção do stream binário da Flash
    └── verify_dump.py              # [Placeholder — Fase 5] Verificação SHA-256 e integridade
```

---

## Hardware e Ligações

### Componentes

- 2× Raspberry Pi Pico (sonda RP2040 + alvo Pico H com conector debug JST-SH)
- 1× Resistor **330 Ω** (proteção/amortecimento série em `SWDIO`)
- 1× Resistor **1 kΩ** (série em `RUN`)
- Cabo JST-SH 3 vias (1,00 mm)
- Display LCD 16×2 com mochila I²C **`PCF8574T`** (endereço `0x27`, jumpers `A0/A1/A2` abertos)
- Conversor de nível lógico bidirecional **`HW-209`** (8 canais MOSFET BSS138, lados `VCCA/A0–A7` e `VCCB/B0–B7`)
- Analisador lógico (ex.: Hantek 6022BL com PulseView / DSView)

### Ligação Sonda → Alvo

Com a Pico H alvo vista de cima e a porta USB no topo, o conector JST-SH de 3 vias tem **Esquerda = `SWCLK` · Meio = `GND` · Direita = `SWDIO`**. Alimentando as duas placas por portas USB separadas, **não interligue `VBUS` nem `3V3`** — conecte apenas o `GND` comum e os sinais abaixo:

| Sinal | GPIO Sonda | Pino físico Sonda | Componente | Pino Alvo | Função |
| :--- | :--- | ---: | :--- | :--- | :--- |
| **SWCLK** | `GP2` | Pino 4 | Direto (JST-SH Pino 1) | `SWCLK` | Clock SWD (sempre saída) |
| **SWDIO** | `GP3` | Pino 5 | Resistor **330 Ω** série (JST-SH Pino 3) | `SWDIO` | Dados bidirecionais |
| **RESET** | `GP14` | Pino 19 | Resistor **1 kΩ** série | `RUN` (Pino 30) | Controle de reset do alvo |
| **GND** | `GND` | Pino 3 (ou 8/18/38) | Direto (JST-SH Pino 2) | `GND` | Referência comum (obrigatório) |

### Display LCD 16×2 I²C via Conversor `HW-209` (`3,3 V ↔ 5 V`)

O módulo `HW-209` utilizado (variante de 8 canais com MOSFETs BSS138, sem pino `OE`) protege os GPIOs de `3,3 V` da sonda contra os pull-ups de `5 V` do barramento I²C da mochila `PCF8574T`, mapeando cada canal diretamente (`A0 ↔ B0`, `A1 ↔ B1`).

| Lado A (`3,3 V` — Sonda RP2040) | Par | Lado B (`5 V` — LCD `PCF8574T` @ `0x27`) |
| :--- | :---: | :--- |
| **`VCCA`** ← `3V3(OUT)` (Pino 36) | — | **`VCCB`** ← `VBUS` (`5 V`, Pino 40) + `VCC` do LCD |
| **`GND`** ← `GND` (Pino 8) | — | **`GND`** ← `GND` comum + `GND` do LCD |
| **`A0`** ↔ `GP4` (`SDA`, Pino 6) | ↔ | **`B0`** ↔ `SDA` do LCD |
| **`A1`** ↔ `GP5` (`SCL`, Pino 7) | ↔ | **`B1`** ↔ `SCL` do LCD |

**Estados exibidos no display (`src/core0/core0_tasks.c`, `i2c0` @ `100 kHz`):**

1. Inicialização: `SWD PROBE v1.0` / `SYS: BOOTING...`
2. Espera por comando: `[ IDLE STATE ]` / `AWAITING HOST...`
3. Reset do alvo: `[ TARGET RST ]` / `ASSERTING LOW...`
4. Entrada SWD v2: `[ LINK CONFIG ]` / `TX: SWDv2 WAKE`
5. Leitura de `DPIDR`: `DPIDR READ` / `REQ CORE ID...` → `IDCODE OK` / `ID: 0x0BC12477`
6. Energização do DAP: `DAP POWER UP` / `REQ CTRL/STAT...`
7. Sonda `MEM-AP` e leitura AHB: `MEM-AP PROBE` / `READ IDR/CPUID..`
8. `Halt`/`Resume` do Core 0: `HALTING CORE0` / `WR DHCSR...` → `CORE0 HALTED` / `DH: 0x03030003` *(mantido por `5 s` antes da retomada automática via `DHCSR` e retorno para `IDLE`)*

---

## Como Compilar e Testar

### Requisitos

| Ferramenta | Versão / Observação |
| :--- | :--- |
| `arm-none-eabi-gcc` | ≥ 13.2 |
| CMake + Ninja | CMake ≥ 3.13 |
| [Pico SDK](https://github.com/raspberrypi/pico-sdk) | submódulo em `lib/pico-sdk` ou `PICO_SDK_PATH` |
| Python 3 + `pyserial` | scripts de host em `tools/` |

### Build

```bash
git clone --recurse-submodules https://github.com/StheffannyNAlves/swd-forensic-extractor.git
cd swd-forensic-extractor

cmake -S . -B build -G Ninja -DPICO_BOARD=pico
cmake --build build
```

Para gravar na sonda: segure `BOOTSEL` ao conectar a Pico sonda na USB e copie `build/dolos.uf2` para a unidade `RPI-RP2`.

### Validação em bancada

```bash
# 1. Validar controle isolado do pino RUN (HOLD ~0 V / RELEASE ~3,3 V)
python3 tools/teste_run_dolos.py

# 2. Executar SWD v2, leitura do IDCODE (0x0BC12477), DAP/MEM-AP e Halt/Resume do Core 0
python3 tools/dolos_host.py
```

---

## Evidências de Bancada e Documentação Técnica

### Fase 3 — Congelamento do Core 0 via `DHCSR` (PulseView @ 4 MHz / 2 M samples)

![Halt do Core 0 via DHCSR no PulseView](docs/assets/phase3/05-core0-halt-dhcsr.png)

*Transação `HALT_CORE` (`+249,9 ms` a `+252,8 ms`): `W TAR = 0xe000edf0` → `W DRW = 0xa05f0003` (`DBGKEY | C_DEBUGEN | C_HALT`) → `W TAR = 0xe000edf0` → `R DRW = 0x00000000` (posted) → `R RDBUFF = 0x03030003` (`S_HALT = 1`).*

### Fase 2 — Leitura SWD limpa sem pausas de TinyUSB (PulseView @ 12 MHz)

![Leitura SWD limpa sem pausas de TinyUSB](docs/assets/phase2/06-idcode-clean-no-usb-stalls.png)

*Transação `IDCODE → OK → 0x0bc12477` (`CH0 = SWCLK`, `CH1 = SWDIO` lado do alvo após `330 Ω`, `CH2 = RUN` após `1 kΩ`) com `SWCLK` contínuo após isolar o Core 1 do TinyUSB e `RUN` estável em `HIGH`.*

→ **Registro completo da Fase 3:** [`docs/dolos_swd_debug_logphase3.md`](docs/dolos_swd_debug_logphase3.md) — retornos tipados `swd_status_t`, energização do DAP (`CTRL/STAT = 0xF0000000`), descoberta do `AHB-AP` (`IDR = 0x04770031`), leituras AHB (`CPUID = 0x410CC601` e `BootROM = 0x0301754D`), `Halt`/`Resume` do Core 0 via `DHCSR` (`0x03030003 → 0x01040000`), correção de deadlock na FIFO, dreno TX USB CDC e **5 capturas curadas do PulseView @ 4 MHz** (`docs/assets/phase3/`).

→ **Registro completo da Fase 2:** [`docs/dolos_swd_debug_logphase2.md`](docs/dolos_swd_debug_logphase2.md) — diário cronológico dos **11 problemas isolados** (pinagem, `RUN`, `STR` em `swd_phy_init`, turnarounds, reset na FSM, cabo JST-SH, bug de amostragem `ACK=4`, remoção do TinyUSB no Core 1 e integração do LCD via `HW-209`), extensão SWD v2 (`swd_write`, `TARGETSEL` e `Dormant Wake`) e todas as **6 capturas comparativas** do PulseView @ 12 MHz.

→ **Especificação Técnica (Rev. 7):** [`docs/especificacao_tecnica.md`](docs/especificacao_tecnica.md) ([versão PDF](docs/Projeto_Dolos_Especificacao_Tecnica_Rev7.pdf)) — arquitetura dual-core, protocolo SWD v2, orçamento quantitativo de throughput (< 60 s), controle dual-core do alvo, tabela de 64 códigos e política de erros (LUT).

---

## Referências

- [RP2040 Datasheet](https://datasheets.raspberrypi.com/rp2040/rp2040-datasheet.pdf) — §2.3.1 (SIO), §2.3.4 (Debug / SWD Multidrop), §2.14 (Resets), §4.7 (Watchdog)
- [ARM ADIv5 Architecture Specification (IHI 0031)](https://developer.arm.com/documentation/ihi0031/latest) — §B4.3 (SW-DP / TARGETSEL), §B5.3 (Dormant Operation)
- [ARMv6-M Architecture Reference Manual](https://developer.arm.com/documentation/ddi0419/latest) — DHCSR, Cortex-M0+
- [TinyUSB](https://docs.tinyusb.org/) — stack USB CDC

---

*Desenvolvido por [Stheffanny N. Alves](https://github.com/StheffannyNAlves)*
