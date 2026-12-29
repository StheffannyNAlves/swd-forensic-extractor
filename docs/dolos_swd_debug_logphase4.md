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

## Próximos passos (Fase 4A)

1. Corrigir linha 105 de `src/swd/swd_phy.S` (`STR r4, [r1, #0x14]` → `STR r4, [r1, #0x18]`), adicionar `swd_clear_errors()` e encapsular helpers IPC em `src/core0/core0_tasks.c`.
2. **4A.1:** Congelar e retomar também o `Core 1` (`CORE1_INSTANCE_ID = 0x11002927`) via `swd_select_target()`.
3. **4A.2:** Verificar/inicializar `XIP_SSI` (`0x18000008`) e validar leituras em `0x10000000` (Boot2 e Tabela de Vetores).
4. **4A.3:** Implementar leitura em blocos de 1 KB com auto-incremento de `TAR` (`AP CSW = 0x23000012`) e pipeline `DRW`.
5. **4A.4:** Ativar política *Safe-Read* e LUT `error_policy` com testes unitários em host.
6. **4A.5:** Implementar double buffer em SRAM compartilhada (`Core 1 → Core 0`) e streaming binário USB CDC.
