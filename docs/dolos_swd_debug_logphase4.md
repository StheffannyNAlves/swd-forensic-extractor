# Projeto Dolos — Log de Depuração SWD (Fase 4)

**Branch:** `fase4` · **Alvo:** RP2040 (Pico H com `blink.uf2`) · **Sonda:** RP2040 (`GP2 SWCLK`, `GP3 SWDIO`, `GP14 RUN`, LCD 16×2 I²C via `HW-209`)  
**Escopo em andamento:** Otimização da camada física (`swd_phy.S`) e núcleo forense da Fase 4A (dual-core halt, SSI/XIP, `TAR` auto-incremento, *Safe-Read*, LUT e streaming via SRAM).

---

## Passo 0 — Otimização e Simetria da Camada Física (`src/swd/swd_phy.S`)

Antes de implementar a Fase 4A (onde o throughput passa a importar para a meta `< 60 s` em 2 MB), foi realizada uma revisão técnica sobre `src/swd/swd_phy.S` após inspeção dos sinais no PulseView.

### Gargalos encontrados no PHY herdado das Fases 2–3

1. **Loop `3:` redundante em `readbit()`:** cada bit lido executava **3 loops** (`LOW → leitura pré-borda → HIGH → LOW`), enquanto `writebit()` executava apenas **2 loops** (`LOW → HIGH`). Como o próximo `readbit()` já inicia com `SWCLK = LOW` + loop `1:`, o atraso final dobrava o tempo em `LOW` (~67% LOW / ~33% HIGH), tornando todas as leituras ~50% mais lentas que as escritas.
2. **Ordem invertida nos `turnaround_*`:** `turnaround_host_to_target` e `turnaround_target_to_host` executavam `HIGH → LOW` imediatamente após funções que terminavam baixando `SWCLK`, gerando pulsos estreitos nas transições.
3. **Constante de clock dispersa:** `#200` aparecia repetido diretamente em todas as rotinas em vez de uma constante única.

### Mudanças aplicadas (`052e32b` e `2eebaab` na branch `fase4`)

- Definida constante única `.set SWD_HALF_PERIOD, 200` aplicada a **`writebit`**, **`readbit`**, **`turnaround_host_to_target`** e **`turnaround_target_to_host`**.
- Removido o **3º loop de atraso** ao final de **`readbit()`**, igualando o período de leitura ao período de escrita (`200` + `200`).
- Padronizado **`turnaround_target_to_host`** para o contrato `LOW → HIGH → LOW` antes de reassumir `OE_SET` (`#0x24`).
- *(Observação para ajuste pontual na sequência)*: em **`turnaround_host_to_target`**, a linha 105 ainda mantém `STR r4, [r1, #0x14]` antes do loop `1:` (em vez de `#0x18`), mantendo `SWCLK` em `HIGH` durante os dois loops (`+53710 µs` na Figura 2); será ajustada para `#0x18` para fechar 100% da simetria no próximo commit.

---

## Comparação Antes vs. Depois no PulseView (`2 M samples @ 4 MHz`)

| Métrica / Transação | Fase 3 (`SWD_HALF_PERIOD` implícito, `readbit` 3 loops) | Fase 4 Passo 0 (`2eebaab`) | Ganho observado |
| :--- | :---: | :---: | :--- |
| Leitura de `IDCODE` (`0x0bc12477`) | ~650 µs | **~450 µs** | ~30% mais rápido; barra `0x0bc12477` simétrica |
| Bloco `DP_POWER_UP` (leituras vs. escritas) | Leitura ~50% mais larga | **~300 µs** por pacote | Leitura `0xf0000000` com mesma largura de `0x50000000` |
| Sequência `MEM_PROBE` (`IDR` + `CPUID` + `BootROM`) | ~6,8 ms *(com omissão visual antes de `BootROM`)* | **~5,5 ms** | Todos os **11 pacotes** decodificados sem lacunas |
| Sequência `HALT_CORE` (`DHCSR` write + readback) | ~2,9 ms | **~2,5 ms** | `0xe000edf0` → `0xa05f0003` → `0x00000000` → `0x03030003` limpos |

---

## Evidências de Analisador Lógico — Passo 0 (PulseView @ 4 MHz / 2 M samples)

### Figura 1 — Visão macro da sessão completa (`0` a `+500 ms`)

![Visão macro da sessão em 500 ms](assets/phase4/01-session-500ms-macro-timeline.png)

*Linha do tempo completa de `0` a `+500 ms`: as 5 rajadas SWD (`~+3 ms` `ENTER_SWD`, `~+53 ms` `IDCODE`, `~+149 ms` `DP_POWER_UP`, `~+198 ms` `MEM_PROBE` e `~+251 ms` `HALT_CORE`) separadas pelas atualizações síncronas do LCD I²C (~47 ms cada).*

### Figura 2 — Leitura de `IDCODE` otimizada (`~450 µs`)

![IDCODE rápido após remover loop 3 do readbit](assets/phase4/02-idcode-fast-readbit.png)

*Entre `+53,6 ms` e `+54,1 ms`: `IDCODE → OK → 0x0bc12477` após remover o 3º loop de `readbit()`. Nota-se apenas o pulso `HIGH` estendido em `~+53710 µs` referente ao ajuste pendente na linha 105 de `turnaround_host_to_target`.*

### Figura 3 — `DP_POWER_UP` com larguras uniformes entre escrita e leitura

![DP_POWER_UP simétrico no PulseView](assets/phase4/03-dp-power-up-equal-width.png)

*Entre `+148,5 ms` e `+150,6 ms`: `DP ABORT = 0x0000001e` → `DP SELECT = 0x00000000` → `CTRL/STAT = 0x50000000` → `CTRL/STAT = 0xf0000000`, agora com escrita e leitura apresentando a mesma duração.*

### Figura 4 — `MEM_PROBE` completo (`11` pacotes decodificados em ~`5,5 ms`)

![MEM_PROBE com 11 pacotes decodificados](assets/phase4/04-mem-probe-all-11-packets.png)

*Entre `+197,9 ms` e `+203,4 ms`: `AP IDR = 0x04770031`, `AP CSW = 0x23000002`, `CPUID = 0x410cc601`, leitura posted `0x00000000` limpa e assinatura da `BootROM = 0x0301754d`.*

### Figura 5 — `HALT_CORE` limpo (`~2,5 ms`)

![HALT_CORE limpo em 2,5 ms](assets/phase4/05-halt-core-clean.png)

*Entre `+250,7 ms` e `+253,2 ms`: `W TAR = 0xe000edf0` → `W DRW = 0xa05f0003` → `W TAR = 0xe000edf0` → `R DRW = 0x00000000` → `R RDBUFF = 0x03030003` (`S_HALT = 1`) sem erros de decodificação.*

---

## Fechamento do Passo 0 e Base da Fase 4A (4A.1 a 4A.3)

- **`c5e71d6` / `cac0a26` (fechamento do Passo 0):** ajuste da linha 105 de `turnaround_host_to_target` em `src/swd/swd_phy.S` para `#0x18` (simetria completa de clock), adição de `swd_clear_errors()`, helpers IPC e cache/ícones do LCD I2C.
- **`eb7657c` (`4A.1`):** congelamento dual-core via `swd_select_target()` com confirmação de `DLPIDR` (`Core 1 = 0x10000001`, `Core 0 = 0x00000001`) e `DHCSR = 0x03030003` (`S_HALT = 1`).
- **`ea1d43b` (`4A.2`) e `617c3c4` (`4A.3`):** leitura inicial da Flash e leitura em bloco de 1 KB (`swd_mem_read_block()`, `AP CSW = 0x23000012`, pipeline `DRW`, guarda de fronteira `0x400`, gravação em `dolos_dump_buf[2][256]` com `__dmb()`).

---

## Endurecimento contra Alvo Hostil e Integração 4A.4 (commits `da8c47a` a `d1b5a2a`)

1. **Item 1 (`da8c47a`) - Reset via Rescue DP e leitura de `CHIP_RESET`:** `swd_rescue_reset()` aciona `TARGETSEL = 0xF1002927` (`RP2040 Datasheet §2.3.4.2`) e registra `DPIDR = 0x10212927` sem travar o fluxo no valor fixo. Em `MEM_PROBE`, a sonda lê `CHIP_RESET` (`0x40064008`) e registra `HAD_PSM_RESTART` (bit 20). Validado em `blink.uf2` e `BOOTSEL` (`CHIP_RESET st=0 VAL=0X00100000 (HAD_PSM_RESTART=1)`), e capturado no PulseView (`5 M samples @ 4 MHz`) com `RUN` plano em `HIGH` e `RESETS_RESET = 0x01FFFFFF`.
2. **Item 2 (`57db874` / `119f37c`) - Reconfiguração forçada de `XIP_SSI` e leitura sem cache (`0x13000000`):** `xip_ensure_ready()` sempre reseta `IO_QSPI`/`PADS_QSPI`, executa `xip_exit_continuous_read()` (overrides em `PADS_QSPI` `OD|PDE` -> `OD|PUE`, pull-ups em `SD2`/`SD3` para `WP#`/`HOLD#`, `0xFF, 0xFF`, `0xAB` + `100 us`), habilita `XIP_SSI->SER = 1`, configura `XIP_CTRL_CTRL = 0x00000003` + `FLUSH` e lê os cabeçalhos e blocos pelo alias sem cache `0x13000000`. Validado em `BOOTSEL` e `blink.uf2`: `XIP_SSI mode=FORCED prev=0 SSIENR=0x00000001`, `Boot2 w0 = 0x4B32B500`, `CRC32 = 0x7A4EB274`, `MSP = 0x20042000`, `Reset_Handler = 0x1000020B`, bloco de 1 KB em `119,1 ms` a `119,4 ms` (`8,4 KB/s`, `match=OK`).
3. **Item 6 (`845ea9b`) - Padronização de tokens de bloco 1 KB:** firmware (`src/core0/core0_tasks.c`) e host (`tools/dolos_host.py`) padronizados em `DBG:BLK1K_OK` e `DBG:BLK1K_FAIL`, validado no fluxo nominal e com mismatch forçado (`Status: FALHA` em `0,82 s`, sem timeout no host).
4. **Item 3 (`3343531`) - Checagem não bloqueante de Boot2/VTOR:** falha de leitura no barramento SWD segue como erro fatal/abort, mas cabeçalhos fora do padrão geram apenas aviso (`DBG:FLASH_WARN`) sem interromper o dump. Validado com Flash apagada (`0xFFFFFFFF`, `boot2=0 msp=0 rst=0`, seguindo até `DBG:BLK1K_OK`) e com `blink.uf2`.
5. **Item 4 (`9cf88e8` / `502db75`) - Contenção permanente sem retomada de núcleos:** `RESUME_CORE` e `target_reset_high()` removidos; `CMD_HOLD` e `CMD_RELEASE` bloqueados com `C003`; `GP14` (`PIN_TARGET_RUN`) mantido em Hi-Z (`GPIO_IN`, sem pulls internos) em `target_ctrl_init()` e `platform_init()`, operando com pull-up externo de `10 kΩ` (`3V3(OUT)` -> `RUN`) + resistor série de `1 kΩ`. Validado em bancada: sessão encerra com `DBG:SESSION_OK` em `0,87 s` e o LED do `blink.uf2` permanece apagado.
6. **Item 5 (`b352588` / `d1b5a2a`) - Integração da `error_policy`, trava *Safe-Read* e Modelo A estrito:** `src/app/error_policy.c` integrado ao `CMakeLists.txt` e `src/core0/core0_tasks.c`; `fsm_state` unificado em `include/app/probe_state.h`; `safe_ipc_read_block()` exige `target_contained && core0_halted && core1_halted && xip_ready` (disparando `ERR_F001` em violação); `contain_target_on_error()` aplica Modelo A estrito (nunca puxa `RUN` para `LOW`, emite `DBG:TARGET_UNCONTAINED` quando `!target_contained`); `DBG:ERR` emite `sev` e `act` em string (`LUT v1.0.0`) como última linha na USB CDC antes da mudança de estado. Validado no host (`tests/test_error_policy.c`: 22 entradas + `ACTION_RETRY` + 6 fallbacks + `Safe-Read`) e em bancada (`d1b5a2a`: sessões consecutivas em `0,87 s` sem resíduo no CDC, erro pré-contenção `S004` -> `TARGET UNCONTAINED` -> `ABORT` em `0,10 s` ao soltar `SWDIO`, e recuperação imediata pós-`ABORT` em `0,87 s` sem reiniciar a sonda).

### Mapa de Registradores e Resets Tocados no Alvo

| Bloco / Sinal | Endereço / ID | Ação da Sonda Dolos | Finalidade |
| :--- | :--- | :--- | :--- |
| **Rescue DP** | `TARGETSEL = 0xF1002927`, `DP ABORT = 0x1E`, `DP SELECT = 0`, `CTRL/STAT` | Aciona `CDBGPWRUPREQ` e aguarda `CDBGPWRUPACK` (0x1 -> 0x0) | Reseta o RP2040 pelo PSM/BootROM sem executar a Flash (Datasheet §2.3.4.2) |
| **`CHIP_RESET`** | `0x40064008` | Somente leitura do bit 20 (`HAD_PSM_RESTART`, máscara `0x00100000`) | Confirma em `MEM_PROBE` que o alvo veio de reset pelo PSM/Rescue DP |
| **Core 1 / Core 0 `DHCSR`** | `0xE000EDF0` (instâncias `0x11002927` e `0x01002927`) | Escrita `0xA05F0003` (`DBGKEY \| C_DEBUGEN \| C_HALT`) e leitura de `S_HALT=1` | Congela Core 1 e Core 0; nunca escreve retomada após o dump |
| **`RESETS_RESET` / `DONE`** | `0x4000C000` / `0x4000C008` | Pulso de reset somente nos bits 6 (`IO_QSPI`) e 9 (`PADS_QSPI`) | Reconfigura os blocos QSPI/XIP do zero sem depender do estado deixado pelo alvo |
| **`IO_QSPI_*_CTRL`** | `0x40018004` a `0x4001802C` | Configura `FUNCSEL = 0` (`XIP`); overrides temporários em `SS_CTRL` (`0x4001800C`: `0x200` / `0x300` / `0x000`) no `exit_xip` | Coloca os 6 pinos QSPI em função XIP e controla `CSn` durante a saída do modo contínuo |
| **`PADS_QSPI_SD0..SD3`** | `0x40020008` a `0x40020014` | Alterna `OD\|PDE` e `OD\|PUE` no `exit_xip`; mantém `PUE` em `SD2`/`SD3` | Gera clocks com `IO0..IO3` controlados e mantém `WP#`/`HOLD#` em HIGH |
| **`XIP_SSI`** | `0x18000000` a `0x180000F4` | `exit_xip` 8-bit (`CTRLR0 = 0x00070000`, `BAUDR = 6`, `0xFF, 0xFF`, `0xAB` + `100 us`), depois modo XIP (`SSIENR=0`, `CTRLR0=0x001F0300`, `CTRLR1=0`, `BAUDR=4`, `SER=1`, `SPI_CTRLR0=0x03000218`, `SSIENR=1`) | Tira a Flash de Quad Continuous Read / Deep Power-Down e habilita leitura SPI padrão com `CSn` ativo (`SER=1`) |
| **`XIP_CTRL` e Alias Sem Cache** | `0x14000000` (`CTRL`), `0x14000004` (`FLUSH`), `0x13000000` | `CTRL = 0x00000003`, `FLUSH = 1`, leitura da Flash via `0x13000000` (`RP2040_FLASH_NOCACHE_BASE`) | Evita linhas obsoletas de cache XIP; nenhuma escrita na Flash externa |
| **Pino `RUN` (`GP14` da sonda)** | GPIO `14` (`1 kΩ` série + pull-up externo `10 kΩ` para `3V3(OUT)`) | Configurado como `GPIO_IN` sem pulls no boot e mantido em Hi-Z mesmo em erro | Evita bordas `LOW -> HIGH` que iniciariam Flash hostil; `CMD_HOLD`/`CMD_RELEASE` respondem `C003` |

---

## Ainda não validado

- Leitura completa dos 2 MB da Flash externa e streaming binário via USB CDC (`4A.5`).
- Verificação de integridade SHA-256 contra imagem de referência independente (`verify_dump.py`).
- Teste contra um firmware deliberadamente hostil gravado na Flash do alvo (até aqui os ensaios usaram `blink.uf2`, `BOOTSEL` e Flash apagada `0xFFFFFFFF`).
- Captura no PulseView da linha `RUN` especificamente durante a falha pré-contenção (`S004`) e conferência visual da retenção de `2,5 s` no LCD em `case ABORT`.

---

## Próximos passos

1. **4A.5:** implementar double buffer completo em SRAM compartilhada (`Core 1 -> Core 0`) e streaming dos 2 MB via USB CDC (`usb_protocol.c` + `tools/recv_dump.py`).
2. **Fase 4B:** ativar Watchdog no Core 0 (`F003`), buffer circular de logs com abort em overflow e handshake/token de sessão USB.
3. **Fase 5:** elevar clock SWD (`>= 500 kHz`) com caracterização no osciloscópio Hantek 6022BL e verificação SHA-256 (`tools/verify_dump.py`).
