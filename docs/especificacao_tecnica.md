# PROJETO DOLOS

*Sonda Forense Bare-Metal para Aquisição Segura de Firmware via SWD em RP2040*

**Especificação Técnica — Rev. 7**

*Inclui: Arquitetura Multicore · Isolamento de Domínio · Protocolo SWD v2 Multidrop · DAP/MEM-AP e Controle via DHCSR · Display LCD I²C (HW-209) · Buffer Circular de Logs · Caracterização Física do Meio*

> **Metadados da Revisão:** Revisão: **Rev. 7** · Data de referência: **29/12/2026** · Estado validado em hardware: **Fases 0, 1, 2 e 3 (`v0.3-fase3`)** · Repositório: [`StheffannyNAlves/swd-forensic-extractor`](https://github.com/StheffannyNAlves/swd-forensic-extractor)

---

## Changelog — Rev. 6 → Rev. 7

Esta revisão sincroniza a especificação técnica com os resultados experimentais validados em hardware real no encerramento da **Fase 3 (`v0.3-fase3`, 29/12/2026)**, mantendo intacta a fronteira explícita entre o que está **validado em bancada (Fases 0 a 3)** e o que permanece **planejado (Fases 4A/4B e 5A/5B)**.

| Seção | Alteração | Impacto |
| :--- | :--- | :--- |
| Capa / Metadados | Atualização para **Rev. 7 (29/12/2026)** com referência à tag `v0.3-fase3` e Fases 0–3 validadas | Rastreabilidade entre especificação, firmware e tag de release |
| 11.7 / 14.2 | Retorno tipado `swd_status_t` (`SWD_OK`..`SWD_PROTO_ERR`), retries locais em `ACK=WAIT` (`SWD_MAX_WAIT_RETRIES = 8`) e **8 ciclos *idle* (`writebit(0)`)** pós-escrita em `swd_write()` | Conformidade ARM ADIv5 e base determinística para transações DP/AP |
| 3 / 6.4 / 7.2 / 8.2 / 10 / 11.7 / 16 | Validação em hardware do **DAP** (`DP ABORT = 0x0000001E`, `DP CTRL/STAT = 0xF0000000`), **`MEM-AP`** (`AP IDR = 0x04770031`, `AP CSW = 0x23000002`), leituras AHB (`CPUID = 0x410CC601`, `BootROM = 0x0301754D`) e **Halt/Resume do Core 0** via `DHCSR` (`0x03030003 → 0x01040000`, hold 5 s) | Fase 3 concluída com evidência real; Fase 4A isolada como próxima etapa (Core 1 + SSI/XIP + QSPI) |
| 7.7 / 8.2 / 11.2 / 11.12 | Inclusão dos opcodes IPC `0x3333`–`0x6666`, correção de deadlock na FIFO durante `MEM_PROBE` (`src/core1/core1_tasks.c`) e laço de dreno TX USB CDC em rajada (`make_timeout_time_ms(100)`) | Elimina travamento inter-core e truncamento de telemetria USB CDC |
| 6.9 / 11.9 / 12 / 17.3 / 19 | Atualização dos 11 estados ativos da FSM (`v0.3-fase3`), telas do LCD (`DAP POWER UP`, `MEM-AP PROBE`, `HALTING CORE0`, `CORE0 HALTED`), `tools/dolos_host.py` (`timeout=10`) e evidências em `dolos_swd_debug_logphase3.md` | Documentação 100% alinhada ao firmware `src/core0/core0_tasks.c` e ao host |

### Histórico resumido — Rev. 5 → Rev. 6

| Seção (Rev. 6) | Alteração | Impacto |
| :--- | :--- | :--- |
| Capa / 2 / 11.6 | Camada física em Assembly ARM (SIO) com amostragem pré-borda, turnarounds validados e clock de **~104 kHz** @ 125 MHz | Timing real validado na Fase 2 (`v0.2-fase2`, 26/12/2026) |
| 1 / 3 / 6.3 / 7.1 / 20 | Fluxo **SWD v2 multidrop** (`Dormant Wake` + `TARGETSEL 0x01002927`) e leitura de `DPIDR = 0x0BC12477` | Protocolo alinhado ao RP2040 e ao PulseView @ 12 MHz |
| 6.9 / 8.1 / 11.5 / 19 | Display LCD 16×2 I²C (`PCF8574T` @ `0x27`) integrado com conversor **`HW-209`** (`3,3 V ↔ 5 V`) | Proteção elétrica I²C e feedback em tempo real no Core 0 |
| 9.2 / 16 / 21 | Cronograma em Fases `4A/4B` e `5A/5B`, orçamento `< 60 s` e **LUT determinística pura** | Viabilidade física explícita e escopo priorizado |

### Histórico resumido — Rev. 3 → Rev. 5

A revisão anterior (Rev. 5) consolidou quatro conjuntos de decisões arquiteturais sobre as bases das Rev. 2 e Rev. 3:

| Seção (Rev. 5) | Alteração | Impacto |
| :--- | :--- | :--- |
| 4 / 7 (7.7) | Posicionamento explícito como demonstração arquitetural | Honestidade técnica na justificativa |
| 8.2 / 11 (11.12) | Arquitetura multicore: Core 1 SWD / Core 0 I/O | Isolamento de domínio, timing crítico preservado |
| 8.2 / 11 (11.13) | Buffer circular de logs com política de falha determinística | Robustez contra engasgos do sistema operacional host |
| 8.1 / 14 (14.11) | Caracterização física: osciloscópio Hantek no `SWCLK` | Documentação das limitações do meio físico |
| 16 | Fase 3 atualizada com multicore e buffer circular *(reorganizada na Rev. 6)* | Cronograma refletia a arquitetura proposta |
| 23 | Considerações Finais reescritas com posicionamento correto | Discurso alinhado com entrevista técnica |

---

## 1. Tema

Desenvolvimento de uma ferramenta forense bare-metal capaz de adquirir, de forma controlada e verificável, o conteúdo da memória flash externa de um microcontrolador RP2040 alvo, utilizando outro RP2040 como sonda e implementando manualmente o protocolo **SWD v2 (multidrop)** por bit-banging, com transporte USB CDC, validação por hash SHA-256 — incluindo checksums incrementais por bloco — e política explícita de integridade em modo read-only.

## 2. Visão Geral do Projeto

Este projeto propõe a construção de uma sonda forense embarcada baseada em RP2040, cujo objetivo é extrair o conteúdo da memória flash externa de outro RP2040 por meio da interface de debug SWD. Diferentemente de uma ferramenta de debug genérica, o foco aqui não é depuração interativa, mas sim aquisição controlada de firmware, com preocupação explícita com integridade, rastreabilidade e validação do material coletado.

A sonda utiliza uma arquitetura híbrida com fronteiras explícitas: a **camada física SWD** é implementada em **Assembly ARM Cortex-M0+ puro** (acesso direto ao bloco SIO), a **camada de protocolo SWD v2, navegação DAP/MEM-AP e controle via `DHCSR`** é implementada em **C bare-metal**, e a infraestrutura de suporte — inicialização básica, controle de display I²C e transporte USB CDC — utiliza Pico SDK e TinyUSB confinados ao Core 0.

A proposta se diferencia por unir:

- engenharia de baixo nível e acesso bare-metal a hardware
- protocolo de debug SWD v2 implementado manualmente, sem biblioteca pronta
- tratamento de erros centralizado por política explícita (LUT) *(planejado — Fase 4)*
- análise de integridade incremental e validação criptográfica *(planejado — Fase 5)*
- controle explícito de estados e documentação automatizada da sessão
- host ativo com FSM espelhada e suporte a replay de sessão *(planejado — Fase 5)*

## 3. Definição do Problema

Microcontroladores amplamente utilizados em sistemas embarcados frequentemente expõem interfaces de debug que, quando acessíveis, podem permitir inspeção ou leitura de memória. No contexto do RP2040, a memória de programa reside em uma flash externa mapeada em memória, e sua aquisição exige não apenas acesso à interface SWD, mas também o correto controle do estado do alvo e a preparação do subsistema QSPI/XIP antes da leitura.

O problema central deste projeto é, portanto: como desenvolver uma ferramenta bare-metal capaz de adquirir o conteúdo da flash externa de um RP2040 alvo, por meio de outro RP2040, de forma segura, íntegra, reproduzível e com validação do resultado, sem depender de uma stack pronta de debug? Esse problema não é apenas de comunicação serial com hardware. Ele envolve:

- controle do reset do alvo e sincronização de estado *(validado na Fase 2)*
- saída do estado dormente (*Dormant Wake*), seleção multidrop (`TARGETSEL`) e leitura do `DPIDR/IDCODE` *(validado na Fase 2)*
- acesso ao DAP (`DP ABORT`, `CTRL/STAT`), descoberta do `MEM-AP` (`AP IDR`), leitura/escrita AHB e interrupção/retomada do `Core 0` via `DHCSR` *(validado — Fase 3)*
- congelamento complementar do `Core 1` (`0x11002927`) e preparação explícita da interface SSI/QSPI/XIP *(planejado — Fase 4A)*
- leitura sequencial da região de memória mapeada em blocos *(planejado — Fase 4)*
- tratamento de falhas por política centralizada e não por lógica dispersa *(planejado — Fase 4)*
- transporte confiável dos dados ao host, com validação incremental *(planejado — Fase 5)*
- cálculo de hash completo, documentação e replay da sessão *(planejado — Fase 5)*

## 4. Justificativa

A proposta tem relevância técnica, acadêmica e formativa. Do ponto de vista técnico, o projeto explora conceitos importantes de comunicação com hardware via GPIO em baixo nível, protocolos de debug, acesso a memória mapeada, controle de estado de processador alvo, aquisição de dados com validação criptográfica e integração firmware e software hospedeiro.

Do ponto de vista metodológico, o projeto ganha peso por não se limitar a uma prova de conceito. A especificação técnica prevê meta de extração de 2 MB em menos de 1 minuto, validação SHA-256 completa e incremental, política *Safe-Read*, logging de sessão com timestamp, replay de sessão, comparação com ferramenta oficial e máquina de estados com monitoramento e tratamento de falhas por política centralizada.

> **NOVO — Posicionamento Técnico Honesto — Rev. 4**
>
> Este projeto é uma demonstração arquitetural deliberada, não um produto de prateleira finalizado. Operar com clock SWD em até 1 MHz num leiaute de jumpers sobre protoboard implica capacitância parasita, ruído de acoplamento e degradação de borda de sinal — limitações físicas planejadas para caracterização por captura de osciloscópio (seção 14.11) e reconhecidas explicitamente como motivação para o roadmap de PCB dedicada. O valor do projeto não está em fingir que o meio físico é ideal, mas em demonstrar domínio arquitetural sobre as restrições: isolamento de domínio por multicore, política de erros determinística por LUT e robustez contra imprevisibilidade do sistema operacional host via buffer circular. A progressão natural é o roteamento de PCB dedicada com impedância controlada, que eliminará as limitações documentadas e permitirá operar em frequências mais elevadas com timing confiável.

O critério de sucesso deste projeto não é funcionar em produção forense real. É demonstrar domínio arquitetural sobre cada camada do problema — física, protocolo, firmware, integridade e rastreabilidade — com evidência documentada de cada decisão de design. Um engenheiro que leia esta especificação deve ser capaz de identificar o que foi escolhido, por que foi escolhido, o que já está validado em bancada e o que teria que mudar para levar o sistema ao próximo nível. Isso é o que o projeto se propõe a provar, e é por esse critério que deve ser avaliado.

## 5. Objetivo Geral

Desenvolver uma sonda forense bare-metal baseada em RP2040 capaz de adquirir, em modo seguro e read-only, o conteúdo da memória flash externa de um RP2040 alvo via SWD v2, utilizando transporte USB CDC, validação criptográfica por SHA-256 completo e incremental, política de tratamento de falhas centralizada por LUT e registro estruturado e reproduzível da sessão de aquisição. O display LCD 16×2 I²C para reporte de estados e erros — acoplado via conversor de nível lógico bidirecional **`HW-209`** (`3,3 V ↔ 5 V`) — já está **integrado e validado desde a Fase 2 (`v0.2-fase2`) e atualizado para os estados da Fase 3 (`v0.3-fase3`)**.

## 6. Objetivos Específicos

### 6.1 Implementar a interface física entre sonda e alvo *(Validado — Fase 2)*

Projetar e validar a ligação física entre duas placas RP2040 numa protoboard de 1660 pontos, utilizando `SWCLK` (`GP2`), `SWDIO` (`GP3` + resistor `330 Ω` série), cabo JST-SH de 3 vias, `GND` comum e controle do pino `RUN` do alvo (`GP14` + resistor `1 kΩ` série), com instrumentação por analisador lógico **Hantek 6022BL** (`PulseView @ 12 MHz`).

### 6.2 Implementar a camada física do protocolo SWD por bit-banging *(Validado — Fase 2)*

Desenvolver em Assembly ARM Cortex-M0+ (via SIO) rotinas de escrita e leitura de bits, geração de clock (~104 kHz validados na Fase 2), amostragem pré-borda em `readbit()`, turnaround e `line_reset`, sem uso de bibliotecas prontas de debug.

### 6.3 Implementar o protocolo SWD v2 e a etapa de handshake *(Validado — Fase 2)*

Construir a lógica de transmissão de headers, paridade par, leitura de ACK, sequência de saída do estado dormente (**Dormant Wake** — ARM ADIv5.2 §B5.3), seleção multidrop (**`TARGETSEL`**, `0x99` / `0x01002927`) e leitura repetível do `DPIDR/IDCODE` esperado do alvo (`0x0BC12477`).

### 6.4 Controlar o estado do alvo para aquisição segura *(Parcial — reset na Fase 2; halt/resume do Core 0 validado na Fase 3; dual-core na Fase 4A)*

Garantir reset determinístico via pino `RUN` (`GP14`), conectar ao DAP e parar a CPU alvo via `DHCSR` (`C_HALT | C_DEBUGEN`). O RP2040 alvo expõe instâncias SWD v2 multidrop independentes (`Core 0 = 0x01002927`, `Core 1 = 0x11002927` e `Rescue DP = 0xF1002927`): a **Fase 3 (`v0.3-fase3`)** validou a energização do DAP (`CTRL/STAT = 0xF0000000`), a descoberta do `AHB-AP` (`IDR = 0x04770031`), leituras AHB (`CPUID`, BootROM) e o *halt*/*resume* controlado do `Core 0` (`DHCSR = 0x03030003 → 0x01040000`); a **Fase 4A** garantirá que também o `Core 1` esteja parado (ou em reset) antes da leitura da Flash externa.

### 6.5 Preparar a interface QSPI/XIP do alvo *(Planejado — Fase 4A)*

Verificar e, em caso de *cold start* sem Boot Stage 2 executado, configurar via SWD os registradores do controlador **SSI/XIP** em modo leitura padrão (read-only) para habilitar de forma previsível o mapeamento em `0x10000000` antes da extração sequencial.

### 6.6 Realizar a extração sequencial da memória flash *(Planejado — Fase 4)*

Ler a faixa de endereços de `0x10000000` até `0x10200000`, totalizando 2 MB de dados, de forma contínua e organizada em blocos, com hash SHA-256 calculado incrementalmente a cada 64 KB.

### 6.7 Implementar o transporte dos dados ao host *(Parcial — CDC e dreno TX em rajada validados nas Fases 1–3; streaming de dump planejado na Fase 5)*

Transmitir os blocos extraídos via USB CDC para um software no computador responsável por reconstruir o dump final.

### 6.8 Garantir integridade e política de leitura segura *(Planejado — Fases 4 e 5)*

Impor uma política de *Safe-Read*, bloqueando operações de escrita na flash do alvo e validando o dump obtido por meio de SHA-256 completo e checksums intermediários.

### 6.9 Implementar o display de status e reporte de erros *(Validado — Fases 2 e 3; códigos completos na Fase 4)*

Integrar um display LCD 16×2 via I²C (`i2c0` @ `100 kHz`, `GP4` SDA / `GP5` SCL, mochila `PCF8574T` @ `0x27`) protegido pelo conversor de nível lógico bidirecional **`HW-209`** (`3,3 V ↔ 5 V`, canais `A0/A1 ↔ B0/B1`) para exibição em tempo real dos estados da FSM e resultados de depuração (cobrindo da inicialização e leitura `IDCODE OK / ID: 0x0BC12477` na Fase 2 até `DAP POWER UP`, `MEM-AP PROBE`, `HALTING CORE0` e `CORE0 HALTED / DH: 0x03030003` com retenção de 5 s na Fase 3). A cobertura completa dos códigos da Seção 20 será adicionada junto da LUT na Fase 4B.

### 6.10 Registrar e documentar a sessão de aquisição *(Planejado — Fase 5)*

Gerar logs de sessão estruturados para replay, registrar eventos relevantes com timestamp, consolidar metadados e produzir um relatório final automatizado.

### 6.11 Validar a ferramenta por testes repetidos e comparação externa *(Planejado — Fase 5)*

Executar testes de estabilidade, extrações repetidas e comparação do hash obtido com o hash de um dump realizado por ferramenta oficial (`picotool`).

### 6.12 Implementar o Módulo de Política de Erros (LUT) *(Planejado — Fase 4)*

> **NOVO — Objetivo adicionado na Rev. 3**
>
> Centralizar toda a lógica de tratamento de erros numa look-up table estática em flash, associando cada código de erro a uma severidade, ação (`RETRY`, `ABORT`, `WARN_CONTINUE`, `FATAL_HALT`) e próximo estado da FSM, eliminando a dispersão de lógica condicional pelo código e tornando a política de recuperação testável de forma isolada.

### 6.13 Implementar FSM espelhada no host e replay de sessão *(Planejado — Fase 5)*

> **NOVO — Objetivo adicionado na Rev. 3**
>
> O software host deve manter uma FSM espelhada que rastreia o estado atual da sonda em tempo real, permitindo detectar travamentos antes do watchdog disparar, registrar a duração exata de cada fase e gerar logs estruturados suficientemente detalhados para que qualquer sessão possa ser reconstruída e auditada offline.

## 7. Fundamentação Conceitual

### 7.1 Interface de Debug SWD

SWD é um protocolo serial de debug utilizado em arquiteturas ARM, permitindo acesso a registradores de debug, portas de acesso e regiões de memória do sistema alvo. No RP2040, o debug segue o padrão **SWD v2 multidrop (ARM ADIv5.2)**, exigindo saída explícita do estado dormente (*Dormant Wake* via *Selection Alert Sequence* de 128 bits + código de ativação `0x1A`) e seleção explícita da instância por `TARGETSEL` (`0x01002927` para o Core 0) antes da leitura do `DPIDR`. A implementação é manual, por bit-banging em Assembly ARM, para explicitar o funcionamento da interface sem terceirizar o entendimento para uma biblioteca pronta.

### 7.2 Controle do Estado do Alvo

A leitura segura da memória depende do alvo estar em estado previsível. Por isso, a sonda controla o pino `RUN` do RP2040 (`GP14`) e, na **Fase 3 (`v0.3-fase3`)**, validou em hardware o *halt* e o *resume* controlados do `Core 0` (`0x01002927`) via `DHCSR` (`0xE000EDF0` → `0x03030003` com `S_HALT = 1` por 5 s, seguido de retomada limpa em `0x01040000`). Como o RP2040 é dual-core, a **Fase 4A** estende o controle ao `Core 1` (`0x11002927`, ou manutenção explícita em reset), eliminando acessos concorrentes do alvo à QSPI/XIP ou DMA durante a aquisição.

### 7.3 Flash Externa e QSPI/XIP

No RP2040, a memória de programa reside em uma flash externa acessada por meio do controlador **SSI/XIP** sobre QSPI e mapeada em `0x10000000`. Após um boot normal em que o *Boot Stage 2* já rodou, o mapeamento XIP pode estar ativo; porém, após um reset limpo (*cold start*), a sonda não pode presumir essa configuração e deve inicializar explicitamente os registradores SSI/XIP em modo leitura padrão (read-only) antes da leitura sequencial.

### 7.4 Integridade e Aquisição Forense

Uma aquisição técnica confiável exige não só coleta de bytes, mas também preservação de integridade, política de não modificação, validação por hash, logging e documentação do processo. É isso que diferencia uma leitura casual de uma aquisição minimamente forense.

### 7.5 Árvore de Decisão como Modelo Mental — LUT como Realização

> **NOVO — Fundamentação adicionada na Rev. 3**
>
> O tratamento de erros do Dolos segue implicitamente uma árvore de decisão: a raiz é a severidade do erro (Fatal, Erro, Aviso, Info), e os ramos levam a ações distintas (`FATAL_HALT`, `ABORT`, `RETRY`, `WARN_CONTINUE`). Em vez de implementar essa árvore como estrutura dinâmica com ponteiros — inadequado em bare-metal pela ausência de alocador confiável e pelo caráter não-determinístico do heap — a árvore é realizada como uma look-up table estática em flash. A tabela pré-computa o resultado da navegação da árvore para cada código de erro, entregando a decisão em O(1) sem alocação dinâmica. A árvore existe como modelo de design; a LUT é sua realização no hardware.

### 7.6 Integridade Incremental

> **NOVO — Fundamentação adicionada na Rev. 3**
>
> O cálculo de SHA-256 apenas no final da extração detecta corrupção apenas após 2 MB transferidos. A validação incremental — um checksum a cada 64 KB — permite detectar a corrupção no bloco onde ela ocorreu, reduzir o retrabalho em caso de falha parcial e produzir um relatório de integridade mais granular, relevante em contextos forenses onde dumps parciais podem ser necessários.

### 7.7 Isolamento de Domínio por Arquitetura Multicore

> **NOVO — Fundamentação adicionada na Rev. 5 · Atualizado na Rev. 6**
>
> Executar bit-banging de protocolo SWD, cálculo de hash, transporte USB CDC e atualização de display I²C no mesmo fluxo linear no mesmo core é inviável: qualquer latência introduzida pelo I²C ou pelo USB corrompe o timing crítico do bit-banging (como comprovado na Fase 2, onde duas chamadas temporárias de `transport_send_event()` no Core 1 inseriram pausas de ~125 µs e ~50 µs no `SWCLK`). O RP2040 tem dois cores simétricos que compartilham acesso à SRAM via crossbar, com uma FIFO hardware de 8 entradas para sincronização entre cores.
>
> A decisão de design implementada na Fase 2 — e expandida na Fase 3 para operações DAP/`MEM-AP`/`DHCSR` com opcodes `0x3333`–`0x6666` e dreno TX USB CDC em `100 ms` — divide estritamente os domínios de responsabilidade: o **Core 1** fica 100% dedicado à camada física, ao protocolo SWD e às transações DP/AP, sem chamadas TinyUSB, sem I²C e sem bloqueio em I/O lento. O **Core 0** assume USB CDC, I²C do display LCD (`HW-209`), FSM principal, controle do pino `RUN` (`GP14`) e, na Fase 4, o gerenciamento do buffer circular de logs. Na extração de Flash (Fase 4A), os dados residirão na SRAM compartilhada — a FIFO permanece exclusiva para opcodes, ponteiros e sinais de sincronização, nunca para os blocos de dados em si.
>
> O determinismo da camada física é garantido por design de hardware: o Core 1 acessa os pinos GPIO exclusivamente via **SIO (Single-cycle IO, endereço base `0xD0000000`)**, conectado diretamente ao IOPORT do Cortex-M0+, sem passar pelo crossbar AHB/APB. Conforme especificado na seção 2.3.1 do RP2040 datasheet, acessos ao SIO completam em exatamente 1 ciclo de clock. Isso elimina o jitter de barramento presente em qualquer acesso GPIO convencional e torna o timing do `SWCLK` reproduzível e auditável — um requisito direto da cadeia de custódia forense.

### 7.8 Buffer Circular de Logs e Robustez contra o Host *(Planejado — Fase 4)*

> **NOVO — Fundamentação adicionada na Rev. 4**
>
> A FSM espelhada no host pressupõe que o sistema operacional do PC lê a porta serial com latência aceitável. Na prática, tanto Windows quanto Linux podem engasgar a leitura de porta serial por dezenas de milissegundos sem aviso. A sonda não pode bloquear esperando o host. A solução é um buffer circular de logs em RAM no Core 0: a sonda enfileira entradas de log independente da velocidade do host. Se o host atrasar, a sonda absorve a diferença. Se o buffer circular estourar — indicando que o host está completamente indisponível — a política de erros via LUT entra com `ACTION_ABORT`. A decisão de abortar em vez de descartar entradas de log silenciosamente é deliberadamente draconiana: um log com lacunas invalida a cadeia de custódia forense, portanto uma sessão abortada e íntegra tem mais valor que um dump de 2 MB sem rastro completo do processo.

## 8. Arquitetura do Sistema

### 8.1 Arquitetura Física Final *(Validada na Fase 2)*

O sistema é composto por dois RP2040 numa protoboard de 1660 pontos: a **Sonda** (Raspberry Pi Pico) e o **Alvo** (Raspberry Pi Pico H com conector de debug JST-SH de 3 vias). Quando ambas as placas são alimentadas por portas USB separadas, **`VBUS` e `3V3` não são interligados** — apenas o `GND` comum e os sinais abaixo:

| Sinal | GPIO Sonda | Pino físico Sonda | Componente | Pino Alvo | Função |
| :--- | :--- | ---: | :--- | :--- | :--- |
| **SWCLK** | `GP2` | Pino 4 | Direto (JST-SH Pino 1) | `SWCLK` | Clock SWD (sempre saída) |
| **SWDIO** | `GP3` | Pino 5 | Resistor **330 Ω** série (JST-SH Pino 3) | `SWDIO` | Dados bidirecionais |
| **RESET** | `GP14` | Pino 19 | Resistor **1 kΩ** série | `RUN` (Pino 30) | Controle de reset do alvo |
| **GND** | `GND` | Pino 3 (ou 8/18/38) | Direto (JST-SH Pino 2) | `GND` | Referência comum (obrigatório) |

**Periféricos e instrumentação conectados:**

- **Display LCD 16×2 I²C (`PCF8574T` @ `0x27`, jumpers `A0/A1/A2` abertos)** *(Validado na Fase 2)*: acoplado a `GP4` (`SDA`, pino 6) e `GP5` (`SCL`, pino 7) por meio do conversor de nível lógico bidirecional **`HW-209`** (8 canais MOSFET BSS138, sem pino `OE`), protegendo os GPIOs de `3,3 V` da sonda contra os pull-ups de `5 V` da mochila I²C (`VCCA ← 3V3(OUT)`, `VCCB ← VBUS 5 V`, `A0 ↔ B0` para `SDA`, `A1 ↔ B1` para `SCL`).
- **Hantek 6022BL — modo analisador lógico (`PulseView @ 12 MHz` na Fase 2 e `@ 4 MHz / 500 ms` na Fase 3)** *(Validado — Fases 2 e 3)*: `CH0 = SWCLK`, `CH1 = SWDIO` (lado do alvo após `330 Ω`), `CH2 = RUN` (lado do alvo após `1 kΩ`).
- **Hantek 6022BL — modo osciloscópio** *(Pendente — Seção 14.11 / Fase 5)*: planejado para caracterização analógica de `SWCLK` (tempo de subida/descida, overshoot, undershoot e jitter) em 100 kHz, 500 kHz e 1 MHz.

> **NOVO — Limitação Documentada do Meio Físico — Rev. 4**
>
> Operar com clock SWD em até 1 MHz num leiaute de jumpers sobre protoboard de 1660 pontos implica capacitância parasita distribuída, indutância de trilha e potencial de acoplamento de ruído entre linhas adjacentes. A consequência esperada é a degradação da borda de subida e descida do `SWCLK` — borda arredondada em vez de transição abrupta — que reduz a margem de setup e hold do protocolo. Na Fase 2, o barramento foi validado de forma estável em **~104 kHz**; a caracterização sistemática via osciloscópio (seção 14.11) permanece no roadmap como motivação técnica primária para uma PCB dedicada com impedância controlada.

### 8.2 Arquitetura de Software — Multicore

A solução adota arquitetura multicore com separação estrita de domínios entre os dois cores do RP2040. A separação base via FIFO de hardware (`include/opcodes/ipc_opcodes.h`) foi **validada na Fase 2** e estendida na **Fase 3** para navegação DAP, descoberta do `MEM-AP`, leitura/escrita AHB e `Halt`/`Resume` do Core 0; os blocos de streaming em SRAM compartilhada, LUT de erros e buffer circular de logs entram na **Fase 4**.

| Core | Domínio | Responsabilidades | Implementação | Restrição |
| :--- | :--- | :--- | :--- | :--- |
| **Core 1** | Tempo Real Crítico | Camada física SWD (`writebit`, `readbit`, `turnaround_*`, `line_reset`) ✅; protocolo SWD v2 (`swd_wake_dormant`, `TARGETSEL`, `DPIDR`) ✅; DAP (`DP ABORT`, `CTRL/STAT`), `MEM-AP` (`AP IDR`, `CSW`), leitura/escrita AHB e *halt*/*resume* do `Core 0` via `DHCSR` ✅; congelamento do `Core 1`, SSI/XIP, `TAR` auto-inc QSPI e buffers de SRAM compartilhada ⏳ | Assembly ARM puro (PHY via SIO `0xD0000000`) + C bare-metal (protocolo/DAP) | Zero TinyUSB, zero I²C, zero interrupções no caminho crítico. Acesso GPIO exclusivamente via SIO. Contrato simétrico de FIFO validado na Fase 3; na Fase 4, se a FIFO encher ao sinalizar o Core 0, emite `M004` (Fatal) → `ACTION_FATAL_HALT`. Nunca bloqueia em spin-lock. |
| **Core 0** | I/O e Gerenciamento | FSM principal, controle de `RUN` (`GP14`), USB CDC (TinyUSB com dreno TX `100 ms`) e LCD 16×2 I²C (`HW-209`) ✅; buffer circular de logs, LUT de erros, FSM espelhada de status e leitura dos buffers de SRAM compartilhada ⏳ | C com Pico SDK / TinyUSB | Tolerância à latência do USB e do I²C (chamadas síncronas de LCD não afetam o Core 1). Na Fase 4, gerencia o buffer circular e aciona `ACTION_ABORT` se o buffer estourar. |

## 9. Requisitos do Sistema

### 9.1 Requisitos Funcionais

- **RF01 — Seleção do alvo *(Validado — Fase 2)*:** a sonda deve executar a saída do estado dormente (*Dormant Wake*) e enviar a sequência de seleção multidrop (`TARGETSEL`) antes da leitura do `DPIDR/IDCODE`.
- **RF02 — Controle de estado *(Parcial — `RUN` na Fase 2; halt/resume do Core 0 validado na Fase 3; Core 1 na Fase 4A)*:** a sonda deve controlar o pino `RUN` do alvo (`GP14`) e parar as CPUs do alvo via `DHCSR` antes da aquisição.
- **RF03 — Inicialização da QSPI *(Planejado — Fase 4)*:** a sonda deve configurar via SWD os registradores do alvo necessários para acordar a flash externa antes da leitura.
- **RF04 — Extração segura *(Planejado — Fase 4)*:** a ferramenta deve ler sequencialmente a região de `0x10000000` a `0x10200000`, totalizando 2 MB.
- **RF05 — PC Suite *(Planejado — Fase 5)*:** o software no host deve receber os dados, calcular SHA-256 completo e incremental, e gerar relatório PDF da sessão.
- **RF06 — Display de status *(Validado — Fases 2 e 3; códigos completos na Fase 4)*:** a sonda exibe em tempo real no LCD 16×2 I²C (`PCF8574T` @ `0x27` via conversor `HW-209`) o estado corrente da FSM e o resultado/código de operação.

> **NOVO — RF07 — Rev. 3** *(Planejado — Fase 5)*
>
> O software host deve registrar o log da sessão em formato estruturado suficiente para permitir replay offline de qualquer sessão registrada, incluindo sequência de estados, timestamps, códigos de erro emitidos e ações tomadas pela política de erros.

> **NOVO — RF08 — Rev. 3** *(Planejado — Fase 5)*
>
> A ferramenta deve calcular e registrar hashes SHA-256 intermediários a cada 64 KB extraídos, armazenando esses checksums parciais no relatório final para permitir localização precisa de corrupção em dumps parciais.

### 9.2 Requisitos Não Funcionais

- **RNF01 — Integridade *(Planejado — Fase 4)*:** o sistema deve impedir comandos de escrita na memória flash do alvo, operando em modo *Safe-Read* forçado por software.
- **RNF02 — Desempenho *(Meta — Fases 4A/5A)*:** a extração completa de 2 MB (`524.288` palavras de 32 bits) tem meta de ocorrer em **menos de 60 segundos**. Com auto-incremento de `TAR` (`CSW AddrInc = 0b01`, janelas de 1 KB) e leituras em pipeline via `DRW`, cada palavra exige ~46 ciclos de `SWCLK` (~**24,1 milhões de ciclos** no total). A **~104 kHz** (clock validado na Fase 2 em protoboard), o tempo teórico mínimo é **~232 s (~3 min 50 s)**; portanto, cumprir `< 60 s` exige **auto-incremento de `TAR`** combinado a **`SWCLK ≥ 500 kHz`** (~48–55 s), condicionado à caracterização de borda no osciloscópio Hantek 6022BL (Seção 14.11) e/ou PCB dedicada.
- **RNF03 — Estabilidade *(Parcial — ~104 kHz validados na Fase 2)*:** o clock SWD deve operar de forma estável entre 50 kHz e 1 MHz (faixas de 500 kHz e 1 MHz — necessárias para `RNF02` — sujeitas à caracterização física da Seção 14.11).
- **RNF04 — Watchdog da sonda *(Planejado — Fase 4; detecção de boot por watchdog já existe na FSM)*:** a sonda deve ter watchdog ativo com timeout adequado. Se a sonda travar, o watchdog deve resetá-la e liberar o pino `RUN` do alvo (`HIGH`). O reset por watchdog deve ser distinguido de um `ST_ERROR` normal na FSM.

### 9.3 Segurança da Própria Ferramenta *(Planejado — Fase 4)*

Além da política *Safe-Read*, a ferramenta prevê os seguintes mecanismos de proteção da sonda: handshake de sessão USB com token gerado na inicialização; validação de tamanho e formato de todos os pacotes recebidos via USB CDC antes do processamento; armazenamento do último código de erro em RAM persistente para consulta após reset; e log com timestamp relativo ao início da sessão para rastreabilidade da cadeia de custódia.

## 10. Fluxo de Operação do Sistema

### 10.1 Fluxo Validado até a Fase 3 (`v0.3-fase3`)

1. O Core 1 configura `GP2`/`GP3` em modo `SIO`, ativa pull-up em `GP3` e executa `swd_phy_init()` (`SWCLK LOW`, `SWDIO HIGH`).
2. O Core 0 inicializa a plataforma, TinyUSB CDC, valida o Core 1 via FIFO (`CMD_CORE1_PING` → `RESP_CORE1_PONG`), inicializa o LCD 16×2 I²C (`HW-209`), exibe splash de boot (1,5 s), libera `RUN` em `HIGH` e entra em `IDLE`.
3. Ao receber o comando de início de sessão do host (`tools/dolos_host.py`), o Core 0 executa o pulso de reset em `TARGET_HOLD_RESET`: `target_reset_low()` → `sleep_ms(10)` → `target_reset_high()` → `busy_wait_us(1000)`.
4. O Core 0 envia `CMD_CORE1_ENTER_SWD` pela FIFO; o Core 1 executa a sequência SWD v2 multidrop: `line_reset()` (64 HIGH + 8 LOW) → `swd_wake_dormant()` (8 HIGH → *Selection Alert* 128 bits → 4 LOW → `0x1A` LSB-first) → `line_reset()` → `swd_write_targetsel(0x01002927)` (header `0x99`, 3 ciclos ACK ignorados) → `2× idle LOW`.
5. O Core 0 envia `CMD_CORE1_READ_IDCODE`; o Core 1 lê `DPIDR` (header `0xA5`, `ACK=1 / OK`, **`0x0BC12477`**, paridade par), devolve pela FIFO e o Core 0 emite `DBG:IDCODE_OK` + exibe `IDCODE OK` / `ID: 0x0BC12477` no LCD.
6. Em `DP_POWER_UP`, o Core 0 envia `CMD_CORE1_DP_POWER_UP (0x3333)`; o Core 1 executa `swd_dp_power_up()` (`DP ABORT = 0x0000001E`, `DP SELECT = 0x00000000`, `DP CTRL/STAT = 0x50000000` e polling até **`0xF0000000`**), e o Core 0 emite `DBG:DP_PWR_OK`.
7. Em `MEM_PROBE`, o Core 0 envia `CMD_CORE1_MEM_INIT (0x4444)`; o Core 1 lê `AP IDR` via `SELECT = 0x000000F0` + `AP_REG_IDR` + `RDBUFF` (**`0x04770031`**) e configura `AP CSW = 0x23000002`. Em seguida, lê via `CMD_CORE1_MEM_READ32 (0x5555)` os endereços `0xE000ED00` (`CPUID = 0x410CC601`) e `0x00000010` (`BootROM = 0x0301754D`), emitindo `DBG:MEM_OK`.
8. Em `HALT_CORE`, o Core 0 envia `CMD_CORE1_MEM_WRITE32 (0x6666)` para `DHCSR (0xE000EDF0)` com `0xA05F0003` (`DBGKEY | C_DEBUGEN | C_HALT`), confirma `0x03030003` (`S_HALT = 1`, `DBG:HALT_OK`) e retém `CORE0 HALTED` / `DH: 0x03030003` no LCD por 5 s (mantendo `transport_usb_task()` ativo e o LED do alvo congelado).
9. Ao final dos 5 s, o Core 0 escreve `0xA05F0001` e depois `0xA05F0000` em `DHCSR`, confirma `0x01040000` (`S_HALT = 0`, `C_DEBUGEN = 0`), emite `DBG:RESUME_OK` e retorna a `IDLE`.

### 10.2 Fluxo Completo Alvo da Ferramenta (Fases 0–5)

1. Inicializar USB CDC, GPIOs, Core 1 e LCD 16×2 I²C (`HW-209`). *(Validado — Fase 2)*
2. Executar reset determinístico do alvo via pino `RUN` (`GP14`). *(Validado — Fase 2)*
3. Executar `line_reset()` inicial da interface SWD. *(Validado — Fase 2)*
4. Executar **`swd_wake_dormant()`** (ARM ADIv5.2 §B5.3). *(Validado — Fase 2)*
5. Executar `line_reset()` secundário e seleção do alvo via **`TARGETSEL`** (`0x01002927`). *(Validado — Fase 2)*
6. Ler e validar o `DPIDR / IDCODE` (`0x0BC12477`). *(Validado — Fase 2)*
7. Limpar flags sticky (`DP ABORT`), energizar domínios de debug (`CTRL/STAT`), descobrir o `MEM-AP` (`AP IDR`), validar leituras AHB e executar *halt*/*resume* controlado do `Core 0` (`0x01002927`) via `DHCSR`. *(Validado — Fase 3)*
8. Congelar também o `Core 1` (`0x11002927`, ou mantê-lo em reset), verificar/inicializar a interface **SSI/QSPI/XIP** em modo read-only e configurar `CSW AddrInc = 0b01` (auto-incremento de `TAR`) no `MEM-AP`. *(Planejado — Fase 4A)*
9. Ler a região da flash (`0x10000000`–`0x10200000`) em janelas de 1 KB / blocos via SRAM compartilhada sob política *Safe-Read*; a cada 64 KB um hash intermediário é calculado e enviado ao host. *(Planejado — Fases 4A e 5A)*
10. Ao final, o host valida o SHA-256 completo contra dump de referência (`picotool`) e os checksums intermediários *(Fase 5A)*; na sequência evolutiva *(Fase 5B)*, registra o log JSON da sessão, executa replay offline e gera o relatório PDF.

## 11. Organização em Módulos

### 11.1 Módulo de Inicialização da Sonda (`src/platform/platform_init.c`) *(Validado)*

Responsável por clocks, GPIOs, temporização básica e estado inicial seguro da placa.

### 11.2 Módulo de Transporte USB (`src/transport/usb_transport.c`) *(Validado — Fases 1–3; framing binário na Fase 5)*

Responsável por inicialização da stack TinyUSB, enumeração USB CDC, atendimento periódico da pilha USB, recepção de comandos do host e envio de telemetria/respostas estruturadas (exclusivo no Core 0). Na **Fase 3 (`v0.3-fase3`)**, `transport_send_event()` recebeu laço de envio parcial controlado por `make_timeout_time_ms(100)`, `tud_cdc_write_flush()` e bombeamento de `transport_usb_task()`, eliminando truncamento de mensagens em rajada (como `DBG:HALT ...` + `DBG:HALT_OK`).

### 11.3 Módulo de Controle do Alvo (`src/target/target_ctrl.c`) *(Validado)*

Responsável por controle do pino `RUN` do alvo (`GP14`), entrada e saída de reset e exposição do estado atual do alvo para a aplicação.

### 11.4 Módulo de Aplicação / Controle Local (`src/app/app.c`, `src/core0/core0_tasks.c`) *(Parcial; LUT na Fase 4)*

Responsável por manter a FSM da sonda, validar comandos recebidos, acionar o controle do alvo, coordenar o Core 1 via FIFO e atualizar o LCD. Na Fase 4, toda transição de erro passará pela função `error_policy()` antes de qualquer decisão de estado.

### 11.5 Módulo de Display LCD (`src/display/lcd.c`) *(Validado — Fase 2)*

Responsável pelo acionamento do LCD 16×2 via `i2c0` @ `100 kHz` (`GP4` SDA, `GP5` SCL, mochila `PCF8574T` @ `0x27`) acoplado pelo conversor de nível **`HW-209`** (`3,3 V ↔ 5 V`, `A0/A1 ↔ B0/B1`). Expõe `lcd_set_state()` e `lcd_set_error()`, executando no Core 0 sem interferir no timing SWD do Core 1.

### 11.6 Módulo de Camada Física SWD (`src/swd/swd_phy.S`) *(Validado — Fase 2)*

Responsável pela camada física do protocolo SWD: `swd_phy_init`, `writebit`, `readbit`, `turnaround_host_to_target`, `turnaround_target_to_host` e `line_reset` (64 ciclos `HIGH` + 8 ciclos `LOW`).

Implementado integralmente em **Assembly ARM Cortex-M0+ puro**, acessando os GPIOs exclusivamente via bloco **SIO (`0xD0000000`)**, conectado diretamente ao IOPORT do processador com latência de 1 ciclo de clock (sem passar pelo crossbar AHB/APB):

- `SIO_GPIO_IN` (`offset 0x004`) — lê o estado atual dos pinos
- `SIO_GPIO_OUT_SET` (`offset 0x014`) — força pinos específicos para `HIGH`
- `SIO_GPIO_OUT_CLR` (`offset 0x018`) — força pinos específicos para `LOW`
- `SIO_GPIO_OE_SET` (`offset 0x024`) — habilita saída no `SWDIO` (modo *drive*)
- `SIO_GPIO_OE_CLR` (`offset 0x028`) — coloca `SWDIO` em alta impedância (modo leitura / *turnaround*)

**Regras de temporização validadas em bancada na Fase 2:**

- **Frequência validada:** **~104 kHz** (@ clock de sistema de 125 MHz), com evolução prevista para 500 kHz e 1 MHz na caracterização física (Seção 14.11).
- **Amostragem pré-borda em `readbit()`:** como o alvo atualiza `SWDIO` na borda de subida de `SWCLK` (ARM ADIv5 §B4.3), a leitura de `SIO_GPIO_IN` ocorre no **final da fase `LOW`**, imediatamente **antes** da borda de subida (alinhada à referência CMSIS-DAP `SW_DP.c`).
- **Ordem dos turnarounds validada no PulseView @ 12 MHz:** `turnaround_host_to_target` executa `OE_CLR` antes do pulso de clock (liberando a linha imediatamente para o alvo); `turnaround_target_to_host` executa `OE_SET` após o pulso de clock (evitando contenção no barramento).

### 11.7 Módulo de Protocolo SWD / DAP (`src/swd/swd_proto.c`) *(Validado — Fases 2 e 3)*

Responsável por cabeçalhos SWD, paridade par, leitura de ACK, `swd_wake_dormant()`, `swd_write_targetsel()`, `swd_read_idcode()` (validados na Fase 2) e, validados na **Fase 3 (`v0.3-fase3`)**, por retorno tipado `swd_status_t` (`SWD_OK`, `SWD_WAIT`, `SWD_FAULT`, `SWD_PARITY_ERR`, `SWD_PROTO_ERR`), retry local de `ACK=WAIT` (`SWD_MAX_WAIT_RETRIES = 8`), **8 ciclos *idle* (`writebit(0)`)** pós-escrita em `swd_write()`, energização do DAP (`swd_dp_power_up()` com `DP ABORT`/`CTRL/STAT`/`SELECT`), descoberta e init do `MEM-AP` (`swd_ap_read_idr()`, `swd_mem_init()` com `RDBUFF`) e acesso AHB de 32 bits (`swd_mem_read32()`, `swd_mem_write32()`) usado no `Halt`/`Resume` via `DHCSR`.

### 11.8 Módulo de Aquisição *(Planejado — Fase 4A)*

Responsável por configurar endereço inicial e final e ler dados da flash em blocos utilizando obrigatoriamente **auto-incremento de `TAR` (`CSW AddrInc = 0b01`)** — reescrevendo `TAR` a cada fronteira de **1 KB** conforme ARM ADIv5 — e leituras em *pipeline* via `DRW` fechadas com `DP RDBUFF` ao final de cada bloco. A cada 64 KB extraídos, aciona o cálculo do checksum intermediário e envia o resultado ao host.

### 11.9 Módulo de Transporte Host e Validação (`tools/`) *(Parcial — `teste_run_dolos.py` e `dolos_host.py` validados na Fase 3; `recv_dump.py` e `verify_dump.py` reservados para a Fase 5)*

`tools/teste_run_dolos.py` valida o controle isolado do pino `RUN` (`GP14`), e `tools/dolos_host.py` (`timeout=10` s na porta `/dev/ttyACM*`) dispara a sessão completa e valida a telemetria até `DBG:RESUME_OK`. `recv_dump.py` e `verify_dump.py` (reconstrução do dump, SHA-256 completo e checksums intermediários) permanecem reservados para a Fase 5.

### 11.10 Módulo de Política de Erros (LUT) *(Planejado — Fase 4)*

> **NOVO — Módulo adicionado na Rev. 3**
>
> Centraliza toda a lógica de tratamento de erros numa look-up table estática em flash. Expõe uma única função `error_policy(code)` que recebe um código de erro e retorna a severidade, a ação a tomar (`RETRY`, `ABORT`, `WARN_CONTINUE`, `FATAL_HALT`) e o próximo estado da FSM. Não aloca memória dinamicamente. É completamente testável de forma isolada, sem necessidade de simular hardware. Toda lógica de `if/else` dispersa nos módulos anteriores migra para entradas desta tabela.

```c
typedef struct {
    uint16_t       code;
    severity_t     severity;
    error_action_t action;
    fsm_state_t    next_state;
} error_policy_t;

static const error_policy_t error_table[] = {
    { S101, SEVERITY_WARN,  ACTION_RETRY,      ST_HANDSHAKE },
    { S102, SEVERITY_ERROR, ACTION_ABORT,      ST_ERROR     },
    { F003, SEVERITY_FATAL, ACTION_FATAL_HALT, ST_ABORT     },
    // ...
};
```

### 11.11 Módulo de FSM Espelhada no Host *(Planejado — Fase 5)*

> **NOVO — Módulo adicionado na Rev. 3**
>
> O software Python host mantém uma FSM espelhada que acompanha em tempo real o estado da sonda via mensagens de status recebidas pelo USB CDC. O host detecta travamento se nenhuma transição de estado for recebida dentro de um timeout configurável — antes mesmo de o watchdog da sonda disparar. O módulo também mede e registra a duração de cada fase, permitindo análise de desempenho sessão a sessão.

### 11.12 Módulo de Controle Multicore (`src/core1/core1_tasks.c` — Domínio SWD) *(Validado até a Fase 3; buffers SRAM na Fase 4)*

> **NOVO — Módulo consolidado na Rev. 5 · Atualizado nas Rev. 6 e 7**
>
> Responsável por todo o código executado no Core 1. O módulo é dividido em duas camadas com linguagens distintas:
>
> - **Camada Física (Módulo 11.6):** implementada em Assembly ARM puro. Controla `writebit`, `readbit`, `turnaround_*` e `line_reset` via SIO com determinismo de 1 ciclo. Nenhuma instrução desta camada passa pelo barramento APB.
> - **Camada de Protocolo (Módulo 11.7):** implementada em C bare-metal, sem SDK/TinyUSB no caminho crítico. Constrói as transações SWD v2 em cima da camada física: headers, paridade, ACK, *Dormant Wake*, `TARGETSEL`, leitura de `IDCODE`, acesso a registradores DP/AP e leitura/escrita AHB.
>
> Até a **Fase 3 (`v0.3-fase3`)**, a FIFO de hardware opera com opcodes síncronos (`CMD_CORE1_PING`, `CMD_CORE1_ENTER_SWD`, `CMD_CORE1_READ_IDCODE`, `CMD_CORE1_DP_POWER_UP`, `CMD_CORE1_MEM_INIT`, `CMD_CORE1_MEM_READ32` e `CMD_CORE1_MEM_WRITE32`), respeitando o contrato simétrico de 2 palavras nas leituras/sondas. Na **Fase 4**, após cada bloco extraído, o Core 1 enviará um ponteiro de buffer em SRAM compartilhada via FIFO para o Core 0; se a FIFO estiver cheia, o módulo emitirá `M004` (Overflow de buffer, Fatal) e acionará `ACTION_FATAL_HALT` via LUT, sem bloquear em spin-lock aguardando o Core 0.

### 11.13 Módulo de Buffer Circular de Logs (Core 0) *(Planejado — Fase 4)*

> **NOVO — Módulo adicionado na Rev. 4**
>
> Responsável pelo buffer circular de entradas de log em RAM no Core 0. O Core 0 enfileira entradas de log (`STATE_TRANSITION`, `ERROR`, `ACTION`, `CHECKSUM`) no buffer independentemente da velocidade de leitura do host. O Python host consome o buffer via USB CDC; se o host atrasar, a sonda absorve a diferença sem bloquear. Se o buffer circular estourar — indicando que o host está completamente indisponível por tempo superior ao limite configurável — o módulo aciona `ACTION_ABORT` via LUT. A decisão é deliberadamente draconiana: um log com lacunas invalida a cadeia de custódia forense. Uma sessão abortada e auditável tem mais valor forense que um dump de 2 MB sem rastro completo.

## 12. Máquina de Estados do Sistema

### 12.1 Estados Implementados no Firmware Atual (Fase 3 — `src/core0/core0_tasks.c`)

Os **11 estados** ativos na tag `v0.3-fase3` são: `BOOT`, `PLATFORM_INIT` (inclui check de vida do Core 1 e `lcd_init()`), `IDLE`, `TARGET_HOLD_RESET` (pulso de `10 ms LOW` + `1 ms HIGH` no `GP14`), `ENTER_SWD`, `READ_IDCODE`, `DP_POWER_UP`, `MEM_PROBE`, `HALT_CORE` (retém `CORE0 HALTED` / `DH: 0x03030003` no LCD por 5 s mantendo USB vivo antes de executar o *resume*), `ERROR` e `WATCHDOG_RESET`.

### 12.2 Estados Completos Planejados do Sistema (Fases 4–5)

`ST_BOOT`, `ST_PLATFORM_INIT`, `ST_TARGET_HOLD_RESET`, `ST_SWD_LINE_RESET`, `ST_ENTER_SWD_MODE`, `ST_TARGET_SELECT`, `ST_HANDSHAKE`, `ST_HALT_CORE`, `ST_PREPARE_QSPI`, `ST_CONFIGURE_DAP`, `ST_EXTRACT`, `ST_FINALIZE`, `ST_DONE`, `ST_ABORT`, `ST_WATCHDOG_RESET` e `ST_ERROR`. Em cada transição de estado, o módulo de display LCD já integrado (Seção 19) atualizará a tela com o código `I-xxx` correspondente. `ST_WATCHDOG_RESET` é distinguível de `ST_ERROR` por flag em RAM persistente.

> **NOVO — Integração com Módulo de Política de Erros — Rev. 3** *(Planejado — Fase 4)*
>
> Toda transição de erro originada em qualquer estado da FSM passa obrigatoriamente por `error_policy(code)` antes de determinar o próximo estado. A FSM não contém mais lógica de decisão sobre erros — ela delega completamente ao Módulo de Política de Erros. Isso garante que a política de recuperação seja uniforme, testável e modificável em um único ponto do código.

## 13. Política de Integridade — Safe-Read *(Planejado — Fase 4)*

A política de *Safe-Read* estabelece que a ferramenta não deve executar rotinas de escrita ou apagamento na flash do alvo, deve restringir as operações ao conjunto mínimo necessário para controlar o estado do alvo e permitir leitura, deve tratar qualquer tentativa de operação proibida como violação de integridade da sessão, e não deve aceitar comandos não autorizados via USB CDC.

## 14. Estratégia de Testes

### 14.1 Testes da Camada Física *(Validado a ~104 kHz — Fase 2)*

Verificação visual das formas de onda no PulseView @ 12 MHz, medição de timing, confirmação de turnaround (`OE_CLR`/`OE_SET`), amostragem pré-borda e estabilidade do clock.

### 14.2 Testes de Protocolo *(Validado — Fases 2 e 3)*

Envio da sequência `Dormant Wake` + `TARGETSEL` (`0x01002927`), leitura consistente do `IDCODE` esperado (`0x0BC12477`), retorno tipado `swd_status_t` com tratamento determinístico de erros de `ACK` (`WAIT`, `FAULT`, paridade e inválido), energização do DAP (`CTRL/STAT = 0xF0000000`), leitura de `AP IDR` (`0x04770031`) e leituras AHB (`CPUID = 0x410CC601`, BootROM `0x0301754D`).

### 14.3 Testes de Controle do Alvo *(Parcial — reset na Fase 2; halt/resume do Core 0 validado na Fase 3; Core 1 na Fase 4A)*

Confirmação do pulso de reset via `GP14` (`tools/teste_run_dolos.py`), confirmação de *halt* via `DHCSR` (`0x03030003`, `S_HALT = 1`) com congelamento visual do LED do alvo por 5 s e confirmação de *resume* limpo (`0x01040000`, `S_HALT = 0`).

### 14.4 Testes de Preparação QSPI *(Planejado — Fase 4)*

Tentativa inicial de leitura de pequenos blocos de 4 KB e validação da plausibilidade dos dados retornados.

### 14.5 Testes de Extração Completa *(Planejado — Fase 4)*

Verificação do tamanho final do dump (2 MB), medição do tempo total da extração e verificação dos checksums intermediários por bloco.

### 14.6 Testes de Integridade *(Planejado — Fase 5)*

Cálculo de SHA-256 completo, validação de todos os checksums intermediários e comparação com o hash de um dump obtido via `picotool` oficial.

### 14.7 Testes de Estresse *(Planejado — Fase 5)*

Execução de 50 extrações seguidas, análise de taxa de sucesso, tempo médio e ocorrência de falhas.

### 14.8 Testes de Segurança da Sonda *(Planejado — Fase 4)*

Verificar que comandos enviados sem o token de sessão correto são rejeitados com `C001`. Verificar que pacotes malformados não travam a sonda. Verificar que o watchdog reseta a sonda e libera o `RUN` do alvo em caso de travamento simulado.

### 14.9 Testes da Política de Erros (LUT) *(Planejado — Fase 4)*

> **NOVO — Categoria de teste adicionada na Rev. 3**
>
> Testes unitários isolados da função `error_policy(code)`, sem necessidade de simular hardware. Para cada código de erro da tabela, verificar que a severidade, a ação e o próximo estado retornados correspondem à especificação. Esta é a única categoria de testes do projeto que pode ser executada integralmente em ambiente de desenvolvimento, sem o hardware físico.

### 14.10 Testes de Replay de Sessão *(Planejado — Fase 5)*

> **NOVO — Categoria de teste adicionada na Rev. 3**
>
> Capturar o log estruturado de uma sessão real, executar o replay offline e verificar que a sequência de estados, códigos de erro e ações reconstruída é idêntica à sessão original. Testar também sessões com falhas intermediárias para garantir que o replay reproduz fielmente o comportamento de recuperação.

### 14.11 Caracterização Física do Meio — Osciloscópio Hantek 6022BL *(Planejado — Fase 5A)*

> **NOVO — Categoria de teste adicionada na Rev. 4 · Conectada a `RNF02` na Rev. 6**
>
> Captura sistemática da forma de onda do `SWCLK` com osciloscópio **Hantek 6022BL** em diferentes frequências de operação (100 kHz, 500 kHz, 1 MHz) para documentar a degradação de borda causada pela capacitância parasita do leiaute de jumpers sobre protoboard e **validar a viabilidade física prática da meta `RNF02` (`< 60 s`, que exige `SWCLK ≥ 500 kHz` com `TAR` auto-incremento)**. As capturas devem registrar: tempo de subida (10%–90%), tempo de descida, overshoot e undershoot, e jitter de período. Os prints das capturas vão diretamente para a documentação do repositório GitHub, com análise técnica explicando por que a degradação observada é a motivação física concreta para o roadmap de PCB dedicada com impedância controlada.

## 15. Análise Esperada dos Resultados

### 15.1 Correção Funcional

Verificar se a ferramenta conecta corretamente ao alvo, lê o `IDCODE` esperado *(Fase 2)*, energiza o DAP, lê AHB e controla o `Core 0` via `DHCSR` *(Fase 3)*, prepara a flash externa, extrai os 2 MB completos e entrega o dump íntegro no host com todos os checksums intermediários validados *(Fases 4–5)*.

### 15.2 Desempenho

Comparar o tempo real de extração obtido (com auto-incremento de `TAR` e o maior clock estável validado em 14.11) frente ao piso teórico (**~232 s a 104 kHz** vs. **~48–55 s a 500 kHz**) e à meta `< 60 s` (`RNF02`). Analisar a distribuição de tempo por fase usando os timestamps do log de sessão.

### 15.3 Confiabilidade

Avaliar repetibilidade, taxa de sucesso e robustez frente a testes contínuos. Discutir gargalos em timing do SWD, preparação da QSPI, throughput do transporte USB e tratamento de erros em sessões reais.

### 15.4 Qualidade da Cadeia de Custódia

> **NOVO — Análise adicionada na Rev. 3**
>
> Avaliar a completude do log de sessão como evidência forense: timestamps cobrindo todas as fases, checksums intermediários localizando eventuais corrupções, registro das ações tomadas pela política de erros em cada falha e capacidade de replay offline fiel. A qualidade da cadeia de custódia é um diferencial direto em contextos de análise forense real.

## 16. Cronograma e Roadmap do Projeto (Fases 0 a 5)

Roadmap alinhado ao `README.md` do repositório (`StheffannyNAlves/swd-forensic-extractor`), subdividindo as Fases 4 e 5 em **núcleo forense (`4A`/`5A`)** e **robustez/polimento (`4B`/`5B`)** para priorizar entrega verificável:

| Fase | Escopo | Status | Marco |
| :--- | :--- | :--- | :--- |
| **Fase 0** | Baseline bare-metal no RP2040: boot manual, árvore de clocks/PLL, GPIO via SIO e UART via MMIO direto | Concluída | `Uart-baremetal-rp2040` |
| **Fase 1** | Fundação e hardware: setup na protoboard 1660, build CMake + Ninja + Pico SDK + TinyUSB, FSM base, controle de `RUN` (`GP14`), USB CDC e CI | Concluída | Tag `v0.1-fase1` |
| **Fase 2** | Núcleo SWD v2: camada física em Assembly ARM (SIO), `Dormant Wake` + `TARGETSEL`, separação multicore base (Core 1 SWD / Core 0 I/O via FIFO), validação no PulseView @ 12 MHz, leitura repetível de `IDCODE` (`0x0BC12477`) e display LCD 16×2 I²C via `HW-209` | Concluída (26/12/2026) | Tag `v0.2-fase2` |
| **Fase 3** | Navegação DAP e controle do `Core 0`: `swd_status_t` + retry `ACK=WAIT` + 8 ciclos *idle*, `DP ABORT` (`0x0000001E`), energização `CTRL/STAT = 0xF0000000`, descoberta `MEM-AP` (`IDR = 0x04770031`, `CSW = 0x23000002`), leitura AHB (`CPUID = 0x410CC601`, BootROM `0x0301754D`) e *halt*/*resume* do `Core 0` via `DHCSR` (`0x03030003 → 0x01040000`) | Concluída (29/12/2026) | Tag `v0.3-fase3` |
| **Fase 4A** | **Núcleo Forense na Sonda:** congelamento dual-core do alvo (`Core 0 + Core 1`), inicialização **SSI/XIP**, leitura sequencial de 2 MB com **`TAR` auto-incremento (`CSW AddrInc`)**, política *Safe-Read* e **LUT incremental** (códigos ativos + fallback determinístico + testes unitários) | Planejada | Próxima etapa (Núcleo MVP) |
| **Fase 4B** | **Robustez Operacional na Sonda:** buffer circular de logs no Core 0, handshake de sessão USB com token e ativação do Watchdog físico (`F003`) | Planejada | Endurecimento |
| **Fase 5A** | **Validação Forense Essencial:** host Python (`recv_dump.py`, `verify_dump.py`), validação **SHA-256 completo contra `picotool`**, checksums incrementais (64 KB) e caracterização de borda no osciloscópio **Hantek 6022BL** (100 / 500 kHz / 1 MHz) para a meta `< 60 s` | Planejada | Núcleo MVP |
| **Fase 5B** | **Auditoria Avançada e Polimento:** FSM espelhada no host, log JSON com replay offline, relatório PDF automatizado e testes de estresse (50×) | Planejada | Polimento |

## 17. Entregáveis

### 17.1 Repositório GitHub

Código-fonte limpo e comentado, build via CMake + Ninja, CI (`arm-none-eabi-gcc` + `clang-format`), organização modular do firmware e do software host, registros de depuração com capturas do analisador lógico e, nas Fases 4–5, testes unitários da LUT e scripts de replay de sessão.

### 17.2 Report PDF *(Planejado — Fase 5)*

Gerado automaticamente pelo software, contendo início e fim do dump em hexadecimal, hash SHA-256 completo, checksums SHA-256 intermediários por bloco de 64 KB com localização de eventuais corrupções, logs da sessão de extração com timestamp de cada evento, sequência de estados percorridos e ações tomadas pela política de erros.

### 17.3 Evidência de Validação *(Fases 2 e 3 entregues; dump na Fase 5)*

Na **Fase 2 (`v0.2-fase2`)**: 6 capturas curadas do PulseView @ 12 MHz (`docs/assets/phase2/`) e log completo em `docs/dolos_swd_debug_logphase2.md`. Na **Fase 3 (`v0.3-fase3`)**: log técnico em `docs/dolos_swd_debug_logphase3.md` com saída validada em bancada via `tools/dolos_host.py` (`CTRL_STAT = 0xF0000000`, `AP IDR = 0x04770031`, `CPUID = 0x410CC601`, `BootROM = 0x0301754D`, `DHCSR = 0x03030003 → 0x01040000`) e correções de IPC/USB CDC; **5 capturas curadas do PulseView @ 4 MHz / 2 M samples** (`docs/assets/phase3/`) cobrindo `DP_POWER_UP` (`0xF0000000`), `MEM_PROBE` (`0x04770031`, `0x410CC601`, `0x0301754D`) e `HALT_CORE` (`0x03030003`). Na **Fase 5**: comparação do SHA-256 obtido pela ferramenta com o SHA-256 de um dump de referência feito via `picotool` oficial, acompanhada de relatório de replay de sessão.

## 18. Watchdog — Decisões de Implementação

### Cenário A — Watchdog na Sonda como Safety Net (adotado)

Se a sonda travar durante uma sessão, o watchdog reseta a sonda automaticamente, evitando que ela fique com o pino `RUN` do alvo preso em `LOW`. O reset por watchdog é distinguido na FSM (`WATCHDOG_RESET` em `core0_tasks.c`), devendo ser registrado em RAM persistente com código `F003` e exibido no LCD já integrado na inicialização subsequente (ativação do watchdog físico prevista para a Fase 4).

### Cenário B — Watchdog do Alvo como Vetor de Reset (complementar)

Acesso aos registradores do watchdog do alvo via SWD para forçar um reset programático, sem depender do pino `RUN`. No projeto atual, com `RUN` conectado (`GP14`), é tratado como recurso secundário.

### Integração com a FSM Espelhada no Host *(Planejado — Fase 5)*

> **NOVO — Adicionado na Rev. 3**
>
> O módulo de FSM espelhada no host detecta travamento da sonda quando nenhuma transição de estado é recebida dentro de um timeout configurável. Isso permite que o operador seja alertado e tome ação antes mesmo de o watchdog físico disparar, reduzindo o tempo de inatividade em sessões longas e fornecendo um ponto de diagnóstico adicional no log.

## 19. Display de Status — Implementação Validada (Fases 2 e 3)

O display LCD 16×2 com mochila I²C **`PCF8574T`** (endereço `0x27`, jumpers `A0/A1/A2` abertos) encontra-se **integrado e validado em bancada** desde a Fase 2 e atualizado para os novos estados na tag `v0.3-fase3`.

- **Barramento:** `i2c0` @ `100 kHz`, `SDA = GP4` (pino 6), `SCL = GP5` (pino 7).
- **Proteção de nível lógico (`3,3 V ↔ 5 V`):** módulo bidirecional **`HW-209`** (8 canais MOSFET BSS138, sem pino `OE`) isolando os GPIOs de `3,3 V` da sonda contra os pull-ups de `5 V` da mochila `PCF8574T` (`VCCA ← 3V3(OUT)`, `VCCB ← VBUS 5 V`, `A0 ↔ B0` para `SDA`, `A1 ↔ B1` para `SCL`).
- **Isolamento temporal:** as chamadas I²C (`src/display/lcd.c`) são síncronas no **Core 0**, o que não introduz latência nem jitter no barramento SWD (confinado ao **Core 1**), embora adicionem ~47 ms entre estados consecutivos da FSM na linha do tempo global.

**Estados atualmente exibidos no display (`src/core0/core0_tasks.c` — `v0.3-fase3`):**

| Etapa | Linha 1 (16 chars) | Linha 2 (16 chars) |
| :--- | :--- | :--- |
| Inicialização | `SWD PROBE v1.0` | `SYS: BOOTING...` |
| Espera por comando | `[ IDLE STATE ]` | `AWAITING HOST...` |
| Reset do alvo | `[ TARGET RST ]` | `ASSERTING LOW...` |
| Entrada SWD v2 | `[ LINK CONFIG ]` | `TX: SWDv2 WAKE` |
| Leitura de `DPIDR` | `DPIDR READ` | `REQ CORE ID...` |
| `IDCODE` validado | `IDCODE OK` | `ID: 0x0BC12477` |
| Energização do DAP | `DAP POWER UP` | `REQ CTRL/STAT...` |
| Sonda `MEM-AP` / AHB | `MEM-AP PROBE` | `READ IDR/CPUID..` |
| Solicitação de *halt* | `HALTING CORE0` | `WR DHCSR...` |
| Core 0 parado (hold 5 s) | `CORE0 HALTED` | `DH: 0x03030003` |

Na Fase 4, o display será estendido para exibir automaticamente os códigos `I-xxx` e o último código de erro emitido pela LUT.

## 20. Tabela de Códigos de Estado e Erro

Todos os códigos seguem as regras: (1) todo código é único; (2) códigos nunca mudam após publicação; (3) cada código tem descrição, causa provável e ação recomendada documentadas no repositório; (4) erros fatais travam a operação de forma segura; (5) o último código fica armazenado em RAM para consulta via USB; (6) **adoção incremental:** cada código efetivamente emitido pelo firmware ativo possui entrada correspondente na LUT (`error_table[]`); códigos ainda reservados para fases futuras caem no fallback determinístico (`ACTION_FATAL_HALT`) caso ocorram indevidamente.

### Categoria B — Boot / Inicialização

| Código | Categoria | Descrição | Severidade |
| :--- | :--- | :--- | :--- |
| B000 | B — Boot | Boot iniciado | Info |
| B001 | B — Boot | Falha na configuração de clocks | Fatal |
| B002 | B — Boot | Falha na inicialização de GPIO | Fatal |
| B003 | B — Boot | Falha na inicialização do timer | Fatal |
| B004 | B — Boot | Falha na alocação de buffers | Fatal |

### Categoria U — USB

| Código | Categoria | Descrição | Severidade |
| :--- | :--- | :--- | :--- |
| U000 | U — USB | USB inicializado | Info |
| U001 | U — USB | Controlador USB não inicializou | Erro |
| U002 | U — USB | Enumeração falhou | Erro |
| U003 | U — USB | Timeout de conexão com host | Aviso |
| U004 | U — USB | Endpoint não configurado | Erro |
| U005 | U — USB | Erro de transmissão | Erro |
| U006 | U — USB | Erro de recepção | Erro |

### Categoria S — SWD

| Código | Categoria | Descrição | Severidade |
| :--- | :--- | :--- | :--- |
| S000 | S — SWD | Interface SWD pronta | Info |
| S001 | S — SWD | Line reset falhou | Erro |
| S002 | S — SWD | Falha na sequência Dormant Wake / entrada SWD v2 | Erro |
| S003 | S — SWD | Alvo não respondeu | Erro |
| S004 | S — SWD | IDCODE inválido | Erro |
| S101 | S — SWD | ACK WAIT persistente | Aviso |
| S102 | S — SWD | ACK FAULT | Erro |
| S103 | S — SWD | ACK inválido | Erro |
| S104 | S — SWD | Erro de paridade | Erro |
| S105 | S — SWD | Timeout de transação | Aviso |
| S106 | S — SWD | Falha de turnaround | Erro |
| S107 | S — SWD | Protocolo fora de sincronismo | Erro |

> *Nota (Rev. 6): o código `S002` foi preservado (regra de imutabilidade) com descrição atualizada da antiga sequência `JTAG-to-SWD` para a sequência SWD v2 validada (`Dormant Wake` + `TARGETSEL`).*

### Categoria T — Controle do Alvo

| Código | Categoria | Descrição | Severidade |
| :--- | :--- | :--- | :--- |
| T000 | T — Alvo | Alvo em reset (`RUN LOW`) | Info |
| T001 | T — Alvo | Alvo liberado (`RUN HIGH`) | Info |
| T002 | T — Alvo | Halt da CPU executado | Info |
| T003 | T — Alvo | Halt falhou — CPU continua rodando | Erro |
| T004 | T — Alvo | Reset pelo watchdog do alvo | Aviso |

### Categoria Q — QSPI / XIP

| Código | Categoria | Descrição | Severidade |
| :--- | :--- | :--- | :--- |
| Q000 | Q — QSPI | QSPI/XIP inicializado | Info |
| Q001 | Q — QSPI | Falha ao configurar registradores XIP | Erro |
| Q002 | Q — QSPI | Flash externa não respondeu | Erro |
| Q003 | Q — QSPI | Timeout na inicialização QSPI | Erro |

### Categoria M — Memória

| Código | Categoria | Descrição | Severidade |
| :--- | :--- | :--- | :--- |
| M000 | M — Memória | Leitura iniciada | Info |
| M001 | M — Memória | Endereço inválido | Erro |
| M002 | M — Memória | Falha de leitura | Erro |
| M003 | M — Memória | Leitura fora da região permitida | Erro |
| M004 | M — Memória | Overflow de buffer | Fatal |
| M005 | M — Memória | Tamanho de bloco inválido | Erro |

### Categoria H — Hash / Integridade

| Código | Categoria | Descrição | Severidade |
| :--- | :--- | :--- | :--- |
| H000 | H — Hash | Cálculo SHA-256 iniciado | Info |
| H001 | H — Hash | Cálculo SHA-256 falhou | Erro |
| H002 | H — Hash | Hash inconsistente | Fatal |
| H003 | H — Hash | Dados corrompidos | Fatal |
| H004 | H — Hash | Checksum intermediário divergente | Erro |

> **NOVO — H004 — Rev. 3**
>
> Código adicionado para cobrir a validação incremental por bloco de 64 KB. Divergência num checksum intermediário aciona `ABORT` e registra o offset do bloco corrompido no log.

### Categoria C — Comunicação com Host

| Código | Categoria | Descrição | Severidade |
| :--- | :--- | :--- | :--- |
| C000 | C — Comm | Canal de comunicação pronto | Info |
| C001 | C — Comm | Comando inválido | Erro |
| C002 | C — Comm | Argumento inválido | Erro |
| C003 | C — Comm | Comando não suportado | Aviso |
| C004 | C — Comm | Checksum de pacote inválido | Erro |
| C005 | C — Comm | Timeout de comando | Aviso |

### Categoria F — Falhas Críticas (Fatal)

| Código | Categoria | Descrição | Severidade |
| :--- | :--- | :--- | :--- |
| F001 | F — Fatal | Assert interno | Fatal |
| F002 | F — Fatal | Estado inválido da FSM | Fatal |
| F003 | F — Fatal | Watchdog acionado | Fatal |
| F004 | F — Fatal | Corrupção de memória detectada | Fatal |
| F005 | F — Fatal | Falha irrecuperável | Fatal |

### Categoria I — Estados Operacionais

| Código | Categoria | Descrição | Severidade |
| :--- | :--- | :--- | :--- |
| I000 | I — Estado | Idle | Info |
| I001 | I — Estado | Inicializando | Info |
| I002 | I — Estado | Aguardando host | Info |
| I003 | I — Estado | Conectando ao alvo | Info |
| I004 | I — Estado | Lendo IDCODE | Info |
| I005 | I — Estado | Extraindo firmware | Info |
| I006 | I — Estado | Calculando hash | Info |
| I007 | I — Estado | Enviando dados | Info |
| I008 | I — Estado | Concluído | Info |

## 21. Módulo de Política de Erros — Detalhamento *(Planejado — Fase 4)*

> **NOVO — Adicionada na Rev. 5**
>
> A lógica de tratamento de erros é centralizada em uma look-up table estática declarada como `const` em flash, sem nenhuma alocação dinâmica. Cada entrada da tabela vincula um código de erro a quatro campos: severidade, ação, próximo estado da FSM e um ponteiro de função para o handler correspondente.
>
> **A LUT é ativa:** o handler embutido em cada entrada executa diretamente a ação associada ao erro — liberar o pino `RUN`, fechar transações pendentes, registrar no buffer circular — sem delegar essa responsabilidade ao código chamador. O campo `next_state` permanece como dado separado; a transição da FSM é responsabilidade do chamador após a execução do handler, mantendo o módulo testável de forma isolada.
>
> A função `error_policy(code)` é o único ponto de decisão sobre erros em todo o firmware. Nenhum outro módulo possui autoridade para desviar fluxos de execução devido a falhas.
>
> **Fallback defensivo determinístico:** em firmware bare-metal voltado à integridade forense, qualquer código inexistente na LUT `const` indica bug de software ou corrupção de memória e **não** deve ser classificado heuristicamente. Caso um código desconhecido, corrompido ou não mapeado chegue a `error_policy()`, o sistema retorna obrigatoriamente `SEVERITY_FATAL` e `ACTION_FATAL_HALT` (liberando `RUN` em `HIGH`). Esse comportamento pessimista e auditável é a barreira de contenção contra estados não mapeados.
>
> **Adoção incremental por fase:** a Seção 20 define o catálogo reservado e imutável de 64 códigos, mas a tabela `error_table[]` cresce de forma incremental acompanhando apenas os códigos efetivamente emitidos pelos módulos ativos (evitando código morto e entradas sem cobertura real).
>
> **Retry com teto determinístico:** erros transitórios de barramento — como `ACK WAIT` (`S101`) — são tratados inteiramente no Core 1, sem envolver o Core 0. O Core 1 executa o retry localmente com contador estático, insere os ciclos de idle necessários e reexecuta o bit-banging. Somente se o teto de tentativas for atingido o Core 1 injeta um erro definitivo na FIFO. O número máximo de tentativas é fixo, documentado e registrado no log de sessão — é parte da cadeia de custódia forense. Erros de conexão física não recebem retry: acionam `ACTION_ABORT` imediato.
>
> **Versionamento:** a LUT expõe uma constante `LUT_VERSION` em flash, registrada no log de sessão e no relatório PDF. Qualquer auditoria futura identifica exatamente qual versão da política foi aplicada durante a extração.

### 21.1 Motivação

Na Rev. 2, a lógica de recuperação de erros estava implícita e dispersa: cada estado da FSM tomava suas próprias decisões sobre o que fazer diante de um código de erro específico. Isso criava três problemas. O primeiro era a inconsistência: o mesmo código de erro podia ser tratado de forma diferente dependendo de qual estado o gerou. O segundo era a impossibilidade de teste isolado: para testar o tratamento de um erro, era necessário simular o hardware inteiro. O terceiro era a dificuldade de manutenção: alterar a política de recuperação exigia caçar lógica em múltiplos arquivos.

### 21.2 Regras de Implementação

A LUT é declarada como `const` e reside em flash, sem nenhuma alocação dinâmica. Cada código **emitido pelo firmware ativo** deve ter exatamente uma entrada na `error_table[]` (adoção incremental sobre o catálogo da Seção 20). A função `error_policy()` é o único ponto de decisão sobre erros em todo o firmware; nenhum outro módulo pode tomar decisões de recuperação diretamente. Se um código não constar na tabela (seja inválido, corrompido ou ainda reservado para fase futura), a função retorna obrigatoriamente `SEVERITY_FATAL` e `ACTION_FATAL_HALT` como fallback determinístico, sem heurísticas.

### 21.3 Ações Disponíveis

| Ação | Comportamento | Uso típico |
| :--- | :--- | :--- |
| `ACTION_RETRY` | Reexecuta a operação atual até N tentativas | `ACK WAIT` persistente (`S101`), timeouts leves |
| `ACTION_ABORT` | Transita para `ST_ABORT` e encerra a sessão com segurança | Erros de protocolo, `IDCODE` inválido |
| `ACTION_WARN_CONTINUE` | Registra o aviso no log e continua a execução | Avisos não críticos que não comprometem a sessão |
| `ACTION_FATAL_HALT` | Transita para `ST_ERROR`, libera `RUN` do alvo e para | Qualquer condição irrecuperável |

### 21.4 Testabilidade

O Módulo de Política de Erros é o único componente do firmware testável sem hardware físico. Um conjunto de testes unitários deve cobrir 100% das **entradas ativas** na `error_table[]`, verificando que cada código retorna a tripla `(severidade, ação, próximo estado)` correta, além de casos de **fallback defensivo** garantindo que códigos inválidos, corrompidos ou não mapeados retornam `SEVERITY_FATAL` + `ACTION_FATAL_HALT`. Esses testes podem ser executados em qualquer máquina com compilador C, sem necessidade do RP2040.

## 22. Replay de Sessão — Detalhamento *(Planejado — Fase 5)*

> **NOVO — Seção adicionada na Rev. 3**
>
> Esta seção especifica o formato do log estruturado e os requisitos de replay que não existiam na Rev. 2.

### 22.1 Motivação

O log da Rev. 2 registrava o que aconteceu durante uma sessão, mas não era suficientemente estruturado para permitir reconstrução offline da sessão. Em contexto forense, a rastreabilidade completa — incluindo a possibilidade de auditar offline qualquer decisão tomada durante a aquisição — é um requisito de cadeia de custódia.

### 22.2 Formato do Log

Cada entrada do log é um objeto JSON com os campos: `timestamp` (relativo ao início da sessão, em milissegundos), `event_type` (`STATE_TRANSITION`, `ERROR`, `ACTION`, `CHECKSUM`, `SESSION_START`, `SESSION_END`), `from_state`, `to_state`, `error_code`, `action_taken`, `checksum_offset` e `checksum_value`. Entradas que não se aplicam a um tipo de evento recebem o valor `null`.

### 22.3 Requisitos de Replay

O script de replay deve ser capaz de receber um arquivo de log e reproduzir offline a sequência completa de estados, erros e ações da sessão original. A saída do replay deve ser comparável linha a linha com o log original. O replay não requer hardware — ele opera apenas sobre o log estruturado.

### 22.4 Integração com o Relatório PDF

O relatório PDF gerado ao final da sessão deve incluir um resumo da sessão reproduzível a partir do log: número de transições de estado, lista de erros emitidos com timestamp e ação aplicada, checksums intermediários com offset, tempo total de cada fase e o hash SHA-256 final. Isso eleva o relatório de um simples dump de bytes a um documento de auditoria forense.

## 23. Considerações Finais

Esta revisão consolida a maturidade técnica construída ao longo das revisões anteriores e incorpora os marcos validados em bancada real até o encerramento da **Fase 3 (`v0.3-fase3`, 29/12/2026)**: a separação dual-core (`Core 1` SWD / `Core 0` I/O), a camada física em Assembly ARM via SIO com amostragem pré-borda (~104 kHz), o protocolo SWD v2 multidrop (`Dormant Wake` + `TARGETSEL`), a leitura repetível do `DPIDR/IDCODE` (`0x0BC12477`), a energização do DAP (`CTRL/STAT = 0xF0000000`), a descoberta do `MEM-AP` (`IDR = 0x04770031`), leituras AHB (`CPUID = 0x410CC601`, `BootROM = 0x0301754D`), o controle de execução do `Core 0` via `DHCSR` (`0x03030003 → 0x01040000`), as correções de deadlock na FIFO e dreno TX USB CDC (`100 ms`), além do display LCD 16×2 I²C protegido pelo conversor `HW-209`.

A protoboard de 1660 pontos não é um ambiente de produção e nunca foi tratada como tal. Passar clock SWD em frequências mais altas (`≥ 500 kHz`, exigidas junto ao auto-incremento de `TAR` para atingir a meta `< 60 s` em 2 MB frente ao piso de ~232 s a 104 kHz) num mar de jumpers implica capacitância parasita, degradação de borda e jitter — fatos a serem medidos sistematicamente via osciloscópio Hantek 6022BL (Seção 14.11), não escondidos. Essa documentação honesta não é um disclaimer de produto ruim; é a demonstração de que o engenheiro entende o que acontece no silício abaixo do código. O roadmap para PCB dedicada com impedância controlada é a consequência natural dessa análise, não uma aspiração vaga.

A arquitetura multicore já provou na prática o problema fundamental que qualquer implementação ingênua teria ignorado: duas simples chamadas de log TinyUSB dentro do `swd_read()` no Core 1 geraram pausas imediatas de ~125 µs e ~50 µs no `SWCLK` e violaram a regra single-core da pilha USB. Ao isolar o Core 1 do TinyUSB e do I²C, o sinal no analisador lógico voltou a ficar limpo e contínuo.

O buffer circular de logs no Core 0 e a LUT incremental e estritamente determinística (sem heurísticas no fallback) fecharão o argumento de robustez nas Fases 4A/4B e 5A/5B: a sonda não confiará no sistema operacional do host para estar disponível no momento certo. Se o buffer estourar, a escolha de abortar (`ACTION_ABORT`) em vez de descartar logs silenciosamente — e de travar (`ACTION_FATAL_HALT`) diante de qualquer código não mapeado — mantém a cadeia de custódia auditável e livre de estados silenciosos.

Com as **Fases 2 e 3 validadas em hardware**, o Dolos passa da camada física à manipulação direta de memória e execução no alvo, preparando o caminho rastreável para a **Fase 4A** (Core 1 + SSI/XIP + extração Flash QSPI) e sustentando suas três dimensões de segurança: a integridade do que coleta (*Safe-Read*, SHA-256 completo e incremental), a integridade de sua própria operação (watchdog, handshake de sessão, multicore com domínios isolados, política de erros centralizada por LUT) e a rastreabilidade do processo de coleta (log estruturado, FSM espelhada, buffer circular, replay de sessão). Cada decisão tem uma justificativa de engenharia — e cada entrega só é marcada como concluída com evidência reproduzível em bancada.
