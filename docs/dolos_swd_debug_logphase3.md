# Projeto Dolos — Log de Depuração SWD (Fase 3)

**Branch:** `fase3` · **Alvo:** RP2040 (Pico H com `blink.uf2`) · **Sonda:** RP2040 (`GP2 SWCLK`, `GP3 SWDIO`, `GP14 RUN`, LCD 16×2 I²C via `HW-209`)  
**Escopo validado:** Retorno tipado (`swd_status_t`), energização do Debug Port (DAP), descoberta do `MEM-AP` (AHB-AP), leitura AHB read-only e `Halt`/`Resume` do Core 0 via `DHCSR` (`0xE000EDF0`).

---

## Contexto

Com a comunicação física em Assembly ARM (`SIO`) e a seleção SWD v2 multidrop (`Dormant Wake` + `TARGETSEL 0x01002927`) validadas na Fase 2 (`v0.2-fase2`, `DPIDR/IDCODE = 0x0BC12477`), a **Fase 3** teve como objetivo atravessar a barreira de identificação e assumir controle efetivo de depuração sobre o **Core 0** do RP2040 alvo:

1. Tratar erros de protocolo e `ACK=WAIT`/`FAULT` na camada `swd_proto`;
2. Limpar flags *sticky* em `DP ABORT` e energizar os domínios de depuração e sistema em `DP CTRL/STAT`;
3. Descobrir o **AHB-AP** via leitura *posted* de `AP IDR` + `DP RDBUFF`, configurar `AP CSW` e validar leituras de 32 bits no barramento AHB;
4. Implementar escrita AHB (`swd_mem_write32`) para congelar e retomar o Core 0 do alvo via registrador `DHCSR`.

---

## Evolução Incremental (Subetapas 3.0 a 3.3)

### 3.0 — Retorno tipado (`swd_status_t`), retries em `ACK=WAIT` e ciclos idle pós-escrita

- **Arquivos:** `include/swd/swd_proto.h`, `src/swd/swd_proto.c`
- **Mudança:** `swd_read()` e `swd_write()` passaram a retornar o enum tipado `swd_status_t`:
  - `SWD_OK = 0` (`ACK = 0b001`)
  - `SWD_WAIT` (`ACK = 0b010`, até `SWD_MAX_WAIT_RETRIES = 8` tentativas)
  - `SWD_FAULT` (`ACK = 0b100`)
  - `SWD_PARITY_ERR` (divergência entre bit de paridade e `calculate_data_parity(data)` na leitura)
  - `SWD_PROTO_ERR` (ponteiro nulo ou código `ACK` inválido na linha)
- **Conformidade ADIv5:** após uma escrita bem-sucedida (`ACK = 0b001`) e envio da palavra + bit de paridade, `swd_write()` agora transmite **8 ciclos *idle* (`writebit(0)`)** para drenar a transação no DP antes do próximo pacote.

### 3.1 — Limpeza de erros *sticky* e energização do DAP (`DP ABORT` / `CTRL/STAT`)

- **Arquivos:** `include/opcodes/ipc_opcodes.h`, `src/swd/swd_proto.c`, `src/core1/core1_tasks.c`, `src/core0/core0_tasks.c`
- **Fluxo (`CMD_CORE1_DP_POWER_UP = 0x3333` / estado `DP_POWER_UP`):**
  1. `swd_write(0, DP_REG_ABORT, 0x0000001EU)` — limpa eventuais flags *sticky* residuais (`DP_REG_ABORT = 0x00`) antes de habilitar os domínios de energia.
  2. `swd_write(0, DP_REG_SELECT, 0x00000000U)` — posiciona `DP_REG_SELECT (0x08)` no banco padrão (`0`).
  3. `swd_write(0, DP_REG_CTRL_STAT, 0x50000000U)` — solicita ativação dos domínios de debug e sistema (`CSYSPWRUPREQ | CDBGPWRUPREQ` em `DP_REG_CTRL_STAT = 0x04`).
  4. *Polling* em até `100` leituras de `DP_REG_CTRL_STAT` até `(ctrl_stat & 0xA0000000U) == 0xA0000000U`.
- **Resultado em bancada:** `DBG:DP_PWR st=0 CTRL_STAT=0xF0000000` seguido de `DBG:DP_PWR_OK`.

### 3.2 — Descoberta do `MEM-AP` e leituras AHB read-only (`CPUID` e BootROM)

- **Arquivos:** `include/opcodes/ipc_opcodes.h`, `src/swd/swd_proto.c`, `src/core1/core1_tasks.c`, `src/core0/core0_tasks.c`
- **Fluxo (`CMD_CORE1_MEM_INIT = 0x4444` e `CMD_CORE1_MEM_READ32 = 0x5555` / estado `MEM_PROBE`):**
  1. **Descoberta do AP (`swd_ap_read_idr`):** seleciona banco `0xF` em `DP_REG_SELECT (0x000000F0U)`, executa leitura *posted* em `AP_REG_IDR (0x0C)` descartando o valor *dummy* da transação anterior e coleta o registrador de identificação real em `DP_REG_RDBUFF (0x0C)`.
     - **Validado:** `DBG:AP_IDR st=0 IDR=0x04770031` (ARM AHB-AP do RP2040).
  2. **Configuração de acesso (`swd_mem_init`):** retorna `DP_REG_SELECT` para `0x00000000U` e grava `AP_REG_CSW (0x00) = 0x23000002U` (acessos AHB de 32 bits, sem auto-incremento de `TAR` para sondagem pontual; o auto-incremento será habilitado na Fase 4A para streaming da Flash).
  3. **Leitura AHB (`swd_mem_read32`):** grava o endereço em `AP_REG_TAR (0x04)`, dispara leitura *posted* em `AP_REG_DRW (0x0C)` e lê a palavra resultante em `DP_REG_RDBUFF (0x0C)`.
- **Leituras validadas em bancada:**
  - `0xE000ED00` (`CPUID`) → `DBG:CPUID st=0 VAL=0x410CC601` (ARM Cortex-M0+ `r0p1`).
  - `0x00000010` (`BootROM`) → `DBG:BOOTROM st=0 VAL=0x0301754D` (assinatura da BootROM RP2040).

### 3.3 — Escrita AHB (`swd_mem_write32`) e `Halt`/`Resume` do Core 0 via `DHCSR`

- **Arquivos:** `include/opcodes/ipc_opcodes.h`, `include/swd/swd_proto.h`, `src/swd/swd_proto.c`, `src/core1/core1_tasks.c`, `src/core0/core0_tasks.c`, `src/transport/usb_transport.c`, `tools/dolos_host.py`
- **Registradores utilizados (`include/swd/swd_proto.h`):**
  - `CORTEX_REG_DHCSR = 0xE000EDF0U`
  - `DHCSR_DBGKEY = 0xA05F0000U`
  - `DHCSR_C_DEBUGEN = (1U << 0)` · `DHCSR_C_HALT = (1U << 1)` · `DHCSR_S_HALT = (1U << 17)`
- **Sequência no estado `HALT_CORE`:**
  1. **Halt:** `swd_mem_write32(CORTEX_REG_DHCSR, 0xA05F0003U)` (`DBGKEY | C_DEBUGEN | C_HALT`) via `CMD_CORE1_MEM_WRITE32 (0x6666)` e releitura de confirmação (`CMD_CORE1_MEM_READ32`).
     - **Validado:** `DBG:HALT st_w=0 st_r=0 DHCSR=0x03030003` (`DHCSR_S_HALT` = 1) e `DBG:HALT_OK`.
  2. **Observação física em bancada:** enquanto o LCD 16×2 exibe `CORE0 HALTED` / `DH: 0x03030003` por `IDCODE_DISPLAY_HOLD_MS = 5000` ms, o LED de usuário da Pico H alvo (rodando `blink.uf2`) permanece congelado e o Core 0 da sonda continua executando `transport_usb_task()`.
  3. **Resume e desabilitação limpa do debug:**
     - `swd_mem_write32(CORTEX_REG_DHCSR, 0xA05F0001U)` (`DBGKEY | C_DEBUGEN`, retirando `C_HALT`);
     - `swd_mem_write32(CORTEX_REG_DHCSR, 0xA05F0000U)` (`DBGKEY`, limpando `C_DEBUGEN`);
     - releitura final de confirmação: `DBG:RESUME st=0/0/0 DHCSR=0x01040000` (`DHCSR_S_HALT` = 0, `C_DEBUGEN` = 0) e `DBG:RESUME_OK`. O LED do alvo volta imediatamente a piscar em tempo real.

---

## Problemas Identificados e Corrigidos na Fase 3

### 1. Deadlock na FIFO inter-core durante `MEM-AP PROBE`

- **Sintoma:** após `DBG:DP_PWR st=0 CTRL_STAT=0xF0000000` e transição para o estado `MEM-AP PROBE`, o firmware travava e o host `tools/dolos_host.py` encerrava por *timeout*.
- **Causa raiz:** o Core 0 enviou `CMD_CORE1_MEM_INIT` (`0x4444`) esperando **duas** respostas bloqueantes da FIFO (`st_idr` e `ap_idr`). Como o `switch (opcode)` em `src/core1/core1_tasks.c` ainda não tratava `CMD_CORE1_MEM_INIT`, o Core 1 executou o ramo `default:`, empilhando apenas **uma** palavra (`RESP_CORE1_FAIL = 0xFFFF`). O Core 0 bloqueou indefinidamente no segundo `multicore_fifo_pop_blocking()`.
- **Correção:** implementação dos casos `CMD_CORE1_MEM_INIT` e `CMD_CORE1_MEM_READ32` no laço do Core 1 (`src/core1/core1_tasks.c`), respeitando rigorosamente o contrato de 2 palavras de resposta (`st` + valor lido).

### 2. Truncamento de telemetria USB CDC em rajada (`DBG:HALT ...` + `DBG:HALT_OK`)

- **Sintoma:** durante os primeiros testes da subetapa 3.3, o host recebeu a linha concatenada/truncada:
  `[Sonda] -> DBG:HALT st_w=0 st_DBG:HALT_OK`
- **Causa raiz:** `transport_send_event()` em `src/transport/usb_transport.c` realizava apenas uma chamada a `tud_cdc_write()`. Quando duas mensagens eram enviadas em sequência rápida sem escoamento prévio do buffer TX do TinyUSB, parte dos bytes da primeira mensagem era descartada caso o endpoint não consumisse tudo de uma só vez.
- **Correção:** reescrita de `transport_send_event()` com laço de envio completo controlado por `make_timeout_time_ms(100)`, acumulação de bytes efetivamente escritos (`sent += n`), `tud_cdc_write_flush()` e serviço ativo de `transport_usb_task()`. Em paralelo, `tools/dolos_host.py` passou a usar `timeout=10` na serial para acomodar sem falso timeout a janela de `5 s` em `CORE0 HALTED`.

---

## Saída Completa Validada em Bancada (Host USB CDC)

Execução real de `python3 tools/dolos_host.py` contra a sonda em `/dev/ttyACM0` (alvo RP2040 Pico H executando `blink.uf2`):

```text
Enviando comando para a sonda (/dev/ttyACM0): ['0xaa', '0x4', '0x0', '0xae']
Comando enviado, aguardando telemetria e resposta...

[Sonda] -> C000
[Sonda] -> DBG:ENTER_SWD
[Sonda] -> DBG:SWD_MODE
[Sonda] -> DBG:IDCODE=0x0BC12477
[Sonda] -> DBG:IDCODE_OK
[Sonda] -> DBG:DP_PWR st=0 CTRL_STAT=0xF0000000
[Sonda] -> DBG:DP_PWR_OK
[Sonda] -> DBG:AP_IDR st=0 IDR=0x04770031
[Sonda] -> DBG:CPUID st=0 VAL=0x410CC601
[Sonda] -> DBG:BOOTROM st=0 VAL=0x0301754D
[Sonda] -> DBG:MEM_OK
[Sonda] -> DBG:HALT st_w=0 st_r=0 DHCSR=0x03030003
[Sonda] -> DBG:HALT_OK
[Sonda] -> DBG:RESUME st=0/0/0 DHCSR=0x01040000
[Sonda] -> DBG:RESUME_OK

SUCESSO: Fase 3 validada (DAP, MEM-AP, Halt e Resume do Core 0)!
Porta serial fechada.
```

---

## Evidências de Analisador Lógico (PulseView @ 4 MHz — 2 M samples)

Todas as capturas abaixo foram adquiridas na bancada real com o analisador lógico **Hantek 6022BL / PulseView** em **`2 M samples @ 4 MHz`** (janela contínua de **500 ms**, ~38 amostras por ciclo do `SWCLK` @ ~104 kHz). A janela de 500 ms permitiu capturar em sequência única as três etapas da Fase 3 apesar dos intervalos de ~47 ms introduzidos pelas atualizações do display LCD I²C entre os estados da FSM:

- `~+146,5 ms`: `DP_POWER_UP`
- `~+196,0 ms`: `MEM_PROBE` (`AP IDR`, `CPUID`, `BootROM`)
- `~+249,9 ms`: `HALT_CORE` (`DHCSR`)

### Figura 1 — Visão geral da energização do DAP (`DP_POWER_UP`)

![Visão geral DP_POWER_UP no PulseView](assets/phase3/01-dp-power-up-overview.png)

*Entre `+146,5 ms` e `+148,6 ms`: sequência completa de limpeza de flags sticky e energização do DAP (`W ABORT = 0x0000001e` → `W SELECT = 0x00000000` → `W CTRL/STAT = 0x50000000` → `R CTRL/STAT = 0xf0000000`).*

### Figura 2 — Zoom em `DP ABORT` (`0x0000001e`) e `DP SELECT` (`0x00000000`)

![Zoom em W ABORT e W SELECT](assets/phase3/02-dp-abort-and-select-zoom.png)

*Entre `+146,5 ms` e `+147,7 ms`: pacotes `W ABORT → OK → 0x0000001e` e `W SELECT → OK → 0x00000000`, confirmando `ACK=1 (OK)` em cada escrita.*

### Figura 3 — Zoom em `DP CTRL/STAT` (`0x50000000` → `0xf0000000`)

![Zoom em W CTRL/STAT e R CTRL/STAT](assets/phase3/03-dp-ctrl-stat-power-ack-zoom.png)

*Entre `+147,5 ms` e `+148,7 ms`: requisição de energia (`W CTRL/STAT → OK → 0x50000000`) seguida da confirmação imediata dos domínios energizados (`R CTRL/STAT → OK → 0xf0000000`).*

### Figura 4 — Descoberta do `MEM-AP` e leituras AHB (`AP IDR`, `CPUID` e BootROM)

![MEM-AP IDR, CSW, CPUID e BootROM](assets/phase3/04-mem-ap-idr-cpuid-bootrom.png)

*Entre `+196,0 ms` e `+202,5 ms`: leitura posted + `RDBUFF` de `AP IDR` (`0x04770031`), configuração `AP CSW` (`0x23000002`), leitura de `SCB->CPUID` em `0xe000ed00` (`0x410cc601`, Cortex-M0+) e assinatura da BootROM em `0x00000010` (`0x0301754d`).*

### Figura 5 — Congelamento do Core 0 via `DHCSR` (`HALT_CORE`)

![Halt do Core 0 via DHCSR no PulseView](assets/phase3/05-core0-halt-dhcsr.png)

*Entre `+249,9 ms` e `+252,8 ms`: escrita de `TAR = 0xe000edf0` (`DHCSR`), escrita de `DRW = 0xa05f0003` (`DBGKEY | C_DEBUGEN | C_HALT`), nova seleção de `TAR = 0xe000edf0`, leitura posted dummy de `DRW` (`0x00000000`) e leitura final em `RDBUFF = 0x03030003` (`S_HALT = 1`).*

---

## Estado atual e próximo passo (Fase 4A)

### Confirmado em hardware real (Fase 3 encerrada)
- Retornos tipados (`swd_status_t`), retry automático em `ACK=WAIT` e 8 ciclos idle pós-escrita validados em `src/swd/swd_proto.c`;
- `DP ABORT` (`0x0000001E`) e energização do DAP (`CTRL/STAT = 0xF0000000`) validados;
- Descoberta do `AHB-AP` (`IDR = 0x04770031`) e leituras AHB de 32 bits (`CPUID = 0x410CC601`, `BootROM = 0x0301754D`) validadas;
- `Halt` (`DHCSR = 0x03030003`) e `Resume` limpo (`DHCSR = 0x01040000`) do Core 0 validados visualmente (LED da Pico H alvo + LCD 16×2 I²C);
- Transporte USB CDC robusto em rajada (`transport_send_event()` com dreno de TX em `100 ms`).

### Próximo passo (Fase 4A — Aquisição Flash QSPI/XIP)
- Selecionar e congelar também o **Core 1** do alvo (`CORE1_INSTANCE_ID = 0x11002927`) para evitar acessos concorrentes à Flash/barramento durante o dump;
- Verificar/configurar a interface **SSI / XIP** para mapeamento estável da Flash QSPI externa (`0x10000000`);
- Configurar auto-incremento de `TAR` em `AP_REG_CSW` e implementar streaming em blocos até **2 MB** (meta < 60 s conforme Especificação Técnica Rev. 7), preparando a camada *Safe-Read* e a LUT de erros na **Fase 4B**.
