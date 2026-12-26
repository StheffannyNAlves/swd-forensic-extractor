# Projeto Dolos — SWD Forensic Extractor

![Status](https://img.shields.io/badge/Status-Fase_2_Validada_(IDCODE)-brightgreen)
![Platform](https://img.shields.io/badge/Platform-RP2040-c51a4a?logo=raspberry-pi)
![Language](https://img.shields.io/badge/Language-C_%2B_ARM_Assembly-00599C?logo=c)
![Toolchain](https://img.shields.io/badge/Toolchain-arm--none--eabi--gcc-orange)
![License](https://img.shields.io/badge/License-MIT-green)

> Sonda bare-metal baseada em RP2040 para comunicação SWD v2 (multidrop) e futura aquisição forense verificável da memória Flash externa de outro RP2040.

---

## O que é este projeto

O **Dolos** transforma uma Raspberry Pi Pico (sonda) em uma ferramenta de comunicação SWD de baixo nível voltada à aquisição forense de firmware. **A extração completa da Flash (até 2 MB em menos de 60 s), a verificação SHA-256 do dump e o relatório estruturado de sessão são metas das próximas fases, ainda não implementadas neste estágio.**

A proposta é implementar o protocolo SWD sem depender de um depurador convencional e evoluir a aquisição sob princípios forenses: integridade verificável, política explícita de não modificação do alvo e evidências auditáveis do processo.

### Origem

Este projeto continua a baseline bare-metal onde o RP2040 foi controlado sem abstrações de SDK (boot manual, clock tree, GPIO via SIO e UART via MMIO direto):

→ **[Ver Fase 0: Uart-baremetal-rp2040](https://github.com/StheffannyNAlves/Uart-baremetal-rp2040)**

---

## Status

### Fase 1 — Concluída (`v0.1-fase1`)

Fundação da sonda validada: ambiente de build, firmware modular, USB CDC funcional e controle do alvo.

- [x] Ambiente CMake + Ninja + TinyUSB configurado com CI (`Build Firmware` + `Lint C`)
- [x] Firmware modular com FSM no Core 0 (`BOOT → PLATFORM_INIT → IDLE`)
- [x] Controle do pino `RUN` do alvo via GPIO (`GP14` + `tools/teste_run_dolos.py`)
- [x] USB CDC enumerado e validado com comandos PC ↔ Sonda

### Fase 2 — Validação SWD / IDCODE (Concluída em 25/12/2026)

Camada física SWD em Assembly ARM Thumb (Cortex-M0+ via SIO) e protocolo SWD v2 multidrop validados em bancada (RP2040 sonda → RP2040 Pico H alvo). Evidências completas em [`docs/dolos_swd_debug_logphase2.md`](docs/dolos_swd_debug_logphase2.md).

- [x] `swd_phy_init` — inicialização de `SIO_GPIO_OE` e estado idle (`SWCLK LOW`, `SWDIO HIGH`)
- [x] `writebit` — transmissão determinística de 1 bit via SIO (~104 kHz @ 125 MHz)
- [x] `readbit` — leitura de 1 bit com chaveamento de direção (`OE_CLR`) e amostragem antes da borda de subida de `SWCLK` (alinhada ao ARM ADIv5 / CMSIS-DAP)
- [x] `turnaround_host_to_target` e `turnaround_target_to_host`
- [x] `line_reset` — 64 ciclos `HIGH` + 8 ciclos `LOW` em Assembly
- [x] `swd_enter_swd_mode` — sequência SWD v2 multidrop completa: `line_reset → swd_wake_dormant (Selection Alert 128 bits + 0x1A) → line_reset → TARGETSEL (0x01002927) → idle`
- [x] Separação Core 0 (USB CDC / FSM) e Core 1 (SWD sem chamadas TinyUSB) via FIFO de hardware
- [x] Validação bit a bit das formas de onda no analisador lógico (PulseView @ 12 MHz)
- [x] Leitura válida e repetível de `ACK=1 (OK)` e `DPIDR / IDCODE = 0x0BC12477` via `tools/dolos_host.py`

### Fase 3 — Próxima etapa (Planejada)

- [ ] Limpeza de flags sticky (`DP ABORT`) e energização dos domínios de debug (`CTRL/STAT`)
- [ ] Navegação DAP / acesso ao `MEM-AP` e halt controlado do RP2040 alvo (`DHCSR`)
- [ ] Leitura verificável da Flash QSPI e pipeline de integridade no host

---

## Arquitetura

A separação dual-core entre **Core 1** (SWD PHY + protocolo) e **Core 0** (FSM + TinyUSB CDC + controle de `RUN`) já está implementada na Fase 2 via FIFO inter-core; componentes de streaming de dump, buffer circular e relatório PDF no host pertencem às fases seguintes.

```mermaid
flowchart TD
    subgraph SONDA["Sonda RP2040 (Projeto Dolos)"]
        direction LR

        subgraph CORE1["Core 1 — Domínio SWD"]
            direction TB
            PHY{{"SWD PHY<br>(Assembly ARM / SIO)"}}
            PROT["Protocolo SWD v2 / DAP<br>(C Bare-metal)"]

            PHY ==>|SIO 1 ciclo| PROT
        end

        subgraph CORE0["Core 0 — Controle e I/O"]
            direction TB
            FSM["FSM + Controle RUN / LCD"]
            USB{{"TinyUSB CDC<br>(Pico SDK)"}}

            FSM <--> USB
        end

        FIFO[("FIFO Inter-core<br>(SIO Hardware)")]

        PROT <===|Opcodes / Respostas| FIFO
        FIFO <===|IPC Síncrono| FSM
    end

    ALVO["Alvo (RP2040 Pico H)<br>DAP / Flash QSPI"]
    HOST["Host (PC - Python)<br>tools/dolos_host.py"]

    PROT ===|SWCLK / SWDIO| ALVO
    FSM ---|GP14 -> RUN| ALVO
    USB <==>|USB CDC| HOST
```

### Decisões de design

- **Bit-banging em Assembly ARM (via SIO `0xD0000000`):** dá controle explícito sobre cada transição de `SWCLK`, `SWDIO` e `OE` para estudo do protocolo e medição direta no analisador lógico.
- **Core 1 dedicado ao SWD e Core 0 exclusivo para TinyUSB:** evita concorrência na pilha TinyUSB (single-core em bare-metal) e elimina pausas de USB no meio das transações SWD.
- **Controle dedicado do pino `RUN` (`GP14`):** permite isolar e validar o reset físico do alvo antes de iniciar a sequência SWD.

---

## Robustez, Erros (LUT) e Safe-Read (Planejados)

- **Política de erros via LUT (`error_policy(code)`):** planejada para classificar falhas em `ACTION_RETRY`, `ACTION_ABORT` e `ACTION_FATAL_HALT` (com liberação de `RUN` em `HIGH`). Ainda não implementada.
- **Política *Safe-Read*:** diretriz planejada para restringir escritas no alvo e preservar evidências durante a futura aquisição da Flash QSPI/XIP. Ainda não validada em extração completa.

---

## Hardware

### Componentes

- 2× Raspberry Pi Pico (sonda RP2040 + alvo Pico H com conector debug JST-SH)
- 1× Resistor **330 Ω** (proteção/amortecimento série em `SWDIO`)
- 1× Resistor **1 kΩ** (série em `RUN`)
- Cabo JST-SH 3 vias (1,00 mm)
- Analisador lógico (ex.: Hantek 6022BL com PulseView / DSView)
- *(Opcional)* Display LCD 16×2 I²C (`PCF8574T` @ `0x27` em `GP4`/`GP5`)

### Ligação Sonda → Alvo

Com a Pico H alvo vista de cima e a porta USB no topo, o conector JST-SH de 3 vias tem **Esquerda = `SWCLK` · Meio = `GND` · Direita = `SWDIO`**. Alimentando as duas placas por portas USB separadas, **não interligue `VBUS` nem `3V3`** — conecte apenas o `GND` comum e os sinais abaixo:

| Sinal | GPIO Sonda | Pino físico Sonda | Componente | Pino Alvo | Função |
| :--- | :--- | ---: | :--- | :--- | :--- |
| **SWCLK** | `GP2` | Pino 4 | Direto (JST-SH Pino 1) | `SWCLK` | Clock SWD (sempre saída) |
| **SWDIO** | `GP3` | Pino 5 | Resistor **330 Ω** série (JST-SH Pino 3) | `SWDIO` | Dados bidirecionais |
| **RESET** | `GP14` | Pino 19 | Resistor **1 kΩ** série | `RUN` (Pino 30) | Controle de reset do alvo |
| **GND** | `GND` | Pino 3 (ou 8/18/38) | Direto (JST-SH Pino 2) | `GND` | Referência comum (obrigatório) |

---

## Como compilar e testar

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

# 2. Executar entrada SWD v2 + leitura do DPIDR / IDCODE (esperado: 0x0BC12477)
python3 tools/dolos_host.py
```

---

## Referências

- [RP2040 Datasheet](https://datasheets.raspberrypi.com/rp2040/rp2040-datasheet.pdf) — §2.3.1 (SIO), §2.3.4 (Debug / SWD Multidrop), §2.14 (Resets), §4.7 (Watchdog)
- [ARM ADIv5 Architecture Specification (IHI 0031)](https://developer.arm.com/documentation/ihi0031/latest) — §B4.3 (SW-DP / TARGETSEL), §B5.3 (Dormant Operation)
- [ARMv6-M Architecture Reference Manual](https://developer.arm.com/documentation/ddi0419/latest) — DHCSR, Cortex-M0+
- [TinyUSB](https://docs.tinyusb.org/) — stack USB CDC

---

*Desenvolvido por [Stheffanny N. Alves](https://github.com/StheffannyNAlves)*
