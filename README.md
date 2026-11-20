# Projeto Dolos — SWD Forensic Extractor

![Status](https://img.shields.io/badge/Status-Sprint_2-blue)
![Platform](https://img.shields.io/badge/Platform-RP2040-c51a4a?logo=raspberry-pi)
![Language](https://img.shields.io/badge/Language-C_(bare--metal_híbrido)-00599C?logo=c)
![Toolchain](https://img.shields.io/badge/Toolchain-arm--none--eabi--gcc_13.2-orange)
![License](https://img.shields.io/badge/License-MIT-green)

> Projeto em desenvolvimento de uma sonda baseada em RP2040 para comunicação SWD e futura aquisição verificável do conteúdo da memória Flash de outro RP2040.

---

## O que é este projeto

O **Dolos** busca transformar uma Raspberry Pi Pico (sonda) em uma ferramenta de aquisição forense de firmware. **A extração de até 2 MB em menos de 60 segundos, a verificação SHA-256 e o registro estruturado da sessão são metas do projeto, ainda não demonstradas neste estágio.** A implementação do protocolo SWD está em andamento, sem depender de uma ferramenta de depuração convencional para realizar a comunicação.

A proposta é estudar a implementação do SWD em baixo nível e, posteriormente, tratar a extração como uma **operação forense**: integridade verificável, política explícita de não modificação do alvo e evidências auditáveis do processo. Essas garantias dependem de implementação e validação futuras.

### Origem

Este projeto é continuação direta de uma fase de pesquisa onde o RP2040 foi controlado sem nenhuma abstração de SDK, boot manual, clock tree manual, GPIO e UART via MMIO direto. Essa fase estabeleceu a base técnica para as decisões de arquitetura aqui tomadas.

→ **[Ver Fase 0: uart-baremetal-rp2040](https://github.com/StheffannyNAlves/uart-baremetal-rp2040)**

---

## Status

### Fase 1 — Concluída

Fundação da sonda validada: ambiente de build, firmware modular, USB CDC funcional e controle do alvo.

- [x] Ambiente CMake + TinyUSB configurado
- [x] Firmware inicial modular com FSM mínima (ST_BOOT → ST_IDLE)
- [x] Controle do pino RUN do alvo via GPIO
- [x] USB CDC enumerado e validado com echo PC ↔ Sonda
- [x] Comandos básicos de controle recebidos e respondidos via USB

### Fase 2 — Em andamento

Implementação da camada física SWD em assembly ARM via SIO e início da camada de protocolo.

- [x] `swd_phy_init` — inicialização de GPIO_OE e estado inicial dos pinos
- [x] `writebit` — transmissão determinística de 1 bit via SIO, timing calibrado por NOPs
- [x] `readbit` — leitura de 1 bit com chaveamento de direção via GPIO_OE
- [x] `turnaround_host_to_target` e `turnaround_target_to_host`
- [x] `line_reset` — 50 ciclos HIGH via loop assembly
- [x] `swd_enter_swd_mode` — sequência completa: line_reset → 0xE79E → line_reset → idle cycles
- [x] Validação das formas de onda no analisador lógico
- [ ] Leitura válida e reproduzível do IDCODE
- [ ] Navegação DAP

---

## Arquitetura

A arquitetura abaixo representa a **organização proposta** para as etapas seguintes; ela não indica que todos os componentes já estejam implementados e validados.

```mermaid
flowchart TD
    %% Estilização e formas semânticas para arquitetura multicore

    subgraph SONDA["Sonda RP2040 (Projeto Dolos)"]
        direction LR

        subgraph CORE1["⚡ CORE 1 (Domínio Crítico / Tempo Real)"]
            direction TB
            PHY{{"SWD PHY<br>(Assembly ARM)"}}
            PROT["Protocolo SWD / DAP<br>(C Bare-metal)"]

            PHY ==>|Timing determinístico| PROT
        end

        subgraph CORE0["CORE 0 (Domínio de I/O e Logs)"]
            direction TB
            BUF[/"Buffer circular de logs em RAM"/]
            USB{{"TinyUSB CDC<br>(Pico SDK)"}}

            BUF -.->|Consumo Assíncrono| USB
        end

        SRAM[("SRAM Compartilhada<br>(FIFO HW)")]

        %% Conexões internas de sincronização
        PROT ===|Push de Ponteiros| SRAM
        SRAM ===|Pull de Ponteiros| BUF
    end

    ALVO["Alvo (RP2040)<br>Flash ROM / QSPI"]
    HOST["Host (PC - Python)<br>FSM Espelhada / PDF"]

    %% Conexões externas
    PROT ===|Barramento SWD| ALVO
    USB <==>|Transporte USB CDC| HOST

    %% Definição de Classes (Paleta Tech/Hardware)
    classDef sonda fill:#1E293B,stroke:#475569,stroke-width:2px,color:#F8FAFC,rx:10,ry:10
    classDef core1 fill:#450A0A,stroke:#EF4444,stroke-width:2px,color:#FECACA,stroke-dasharray: 5 5
    classDef core0 fill:#082F49,stroke:#0EA5E9,stroke-width:2px,color:#BAE6FD,stroke-dasharray: 5 5
    classDef nodeCrit fill:#7F1D1D,stroke:#FCA5A5,stroke-width:1px,color:#FFF
    classDef nodeIO fill:#0284C7,stroke:#7DD3FC,stroke-width:1px,color:#FFF
    classDef mem fill:#4B5563,stroke:#D1D5DB,stroke-width:2px,color:#FFF
    classDef ext fill:#111827,stroke:#10B981,stroke-width:2px,color:#FFF

    class SONDA sonda
    class CORE1 core1
    class CORE0 core0
    class PHY,PROT nodeCrit
    class BUF,USB nodeIO
    class SRAM mem
    class ALVO,HOST ext
```

### Decisões de design

**Por que bit-banging em Assembly e não PIO ou C?**
  A implementação em Assembly permite controlar explicitamente a sequência de instruções e observar os tempos de sinalização. C também pode ser usado para gerar sinais e PIO é outra alternativa válida; a escolha atual prioriza o estudo dos registradores e o controle do protocolo. O determinismo efetivo depende das medições de temporização e da interferência do restante do sistema.
**Por que separar as funções entre Core 1 e Core 0?**
  A separação proposta busca reduzir a interferência de rotinas de comunicação USB sobre as rotinas sensíveis à temporização do SWD. Entretanto, a execução em núcleos distintos, por si só, não garante ausência de jitter: acesso a recursos compartilhados, interrupções e sincronização ainda precisam ser analisados e medidos.
**Por que controlar o pino RUN do alvo?**
  O controle de `RUN` permite solicitar a reinicialização do RP2040 alvo e organizar uma sequência conhecida de testes. Isso **não garante**, por si só, um estado seguro para aquisição forense nem impede todas as modificações de estado ou memória.

---

## Robustez e Tratamento de Erros (LUT)

**Arquitetura prevista:** centralizar o tratamento de falhas em uma tabela estática de políticas (*lookup table*, LUT) e numa função `error_policy(code)`. A implementação e os testes dessas políticas ainda precisam ser confirmados antes que sejam descritos como garantias do firmware.

As falhas são categorizadas por severidade, disparando reações determinísticas imediatas:
- `ACTION_RETRY`: Reexecução de operações (ex: colisões de `ACK_WAIT`).
- `ACTION_ABORT`: Encerramento seguro da sessão preservando os dados coletados até o momento.
- `ACTION_FATAL_HALT`: Paralisação imediata da sonda com liberação do pino `RUN` do alvo em HIGH (mecanismo de *Safety Net* contra travamentos).

---

## Política de integridade: Safe-Read

**Política planejada:** restringir operações que possam modificar o alvo, rejeitar comandos de escrita não autorizados e registrar a integridade da sessão. Essa política ainda não foi validada em uma aquisição completa. O acesso a Flash via SWD e o comportamento de QSPI/XIP exigem avaliação técnica específica; a expressão *Safe-Read* não representa, neste momento, uma garantia de aquisição sem efeitos colaterais.

---

## Hardware

### Componentes

- 2× Raspberry Pi Pico
- 1× Resistor 330 Ω
- 1× Resistor 1 kΩ
- Analisador lógico (ex: Hantek 6022BL com DSView)
- Protoboard e jumpers

### Ligação Sonda → Alvo

| Sinal | GPIO Sonda | Componente | Pino Alvo | Função |
| :------ | :---------- | :----------- | :---------- | :------- |
| SWCLK | `GP2` | Cabo JST SH 1.00mm | `SWCLK` | Clock SWD —> sempre saída |
| SWDIO | `GP3` | Cabo JST SH 1.00mm + Resistor **330 Ω** série | `SWDIO` | Dados bidirecionais |
| RESET | `GP22` | Resistor **1 kΩ** série | `RUN` (pino 30) | Kill switch |
| GND | `GND` | Cabo JST SH 1.00mm | `GND` | Referência comum —> obrigatório |

---

## Como compilar

### Requisitos

| Ferramenta | Versão |
| ------------ | -------- |
| `arm-none-eabi-gcc` | 13.2 |
| CMake | ≥ 3.13 |
| [Pico SDK](https://github.com/raspberrypi/pico-sdk) | em `PICO_SDK_PATH` |

### Build

```bash
git clone https://github.com/StheffannyNAlves/swd-forensic-extractor.git
cd swd-forensic-extractor/firmware

mkdir build && cd build
cmake ..
make -j$(nproc)
```

Para gravar o firmware: mantenha o botão BOOTSEL pressionado ao conectar a Pico sonda ao USB e copie o arquivo `dolos.uf2` **gerado pela compilação** para a unidade de armazenamento USB que aparecer.

---

## Referências

- [RP2040 Datasheet](https://datasheets.raspberrypi.com/rp2040/rp2040-datasheet.pdf) — §2.3.1 (SIO), §4.7 (Watchdog)
- [ARM ADIv5 Architecture Specification](https://developer.arm.com/documentation/ihi0031/latest) — protocolo SWD
- [ARMv6-M Architecture Reference Manual](https://developer.arm.com/documentation/ddi0419/latest) — DHCSR, Cortex-M0+
- [TinyUSB](https://github.com/hathach/tinyusb) — stack USB CDC

---

*Desenvolvido por [Stheffanny N. Alves](https://github.com/StheffannyNAlves)*
