import argparse
import glob
import re
import sys
import time
import serial

RESET = "\033[0m"
BOLD = "\033[1m"
DIM = "\033[2m"
RED = "\033[31m"
GREEN = "\033[32m"
YELLOW = "\033[33m"
CYAN = "\033[36m"




def decode_line(line, summary):
    m = re.match(r"DBG:IDCODE=(0x[0-9A-Fa-f]+)", line)
    if m:
        val = m.group(1).upper()
        summary["DPIDR"] = val
        note = "RP2040 SW-DP v2" if val == "0X0BC12477" else "ID inesperado"
        return badge("ID", CYAN), f"DPIDR = {BOLD}{CYAN}{val}{RESET} {DIM}({note}){RESET}"

    m = re.match(r"DBG:DP_PWR st=(\d+) CTRL_STAT=(0x[0-9A-Fa-f]+)", line)
    if m:
        st, val = int(m.group(1)), m.group(2).upper()
        summary["CTRL/STAT"] = val
        tag = badge("OK", GREEN) if st == 0 else badge("ERR", RED)
        return tag, f"DAP Power-Up st={st} CTRL/STAT={BOLD}{CYAN}{val}{RESET} {DIM}(CDBGPWRUPACK + CSYSPWRUPACK){RESET}"

    m = re.match(r"DBG:AP_IDR st=(\d+) IDR=(0x[0-9A-Fa-f]+)", line)
    if m:
        st, val = int(m.group(1)), m.group(2).upper()
        summary["AP IDR"] = val
        tag = badge("OK", GREEN) if st == 0 else badge("ERR", RED)
        return tag, f"MEM-AP st={st} IDR={BOLD}{CYAN}{val}{RESET} {DIM}(ARM AHB-AP){RESET}"

    m = re.match(r"DBG:CPUID st=(\d+) VAL=(0x[0-9A-Fa-f]+)", line)
    if m:
        st, val = int(m.group(1)), m.group(2).upper()
        summary["CPUID"] = val
        tag = badge("OK", GREEN) if st == 0 else badge("ERR", RED)
        return tag, f"CPUID st={st} VAL={BOLD}{CYAN}{val}{RESET} {DIM}(Cortex-M0+ r0p1){RESET}"

    m = re.match(r"DBG:RESCUE st=(\d+) DPIDR=(0x[0-9A-Fa-f]+)", line)
    if m:
        st, val = int(m.group(1)), m.group(2).upper()
        summary["Rescue DPIDR"] = val
        tag = badge("RST", CYAN) if st == 0 else badge("ERR", RED)
        return tag, f"Rescue DP st={st} DPIDR={BOLD}{CYAN}{val}{RESET}"

    m = re.match(r"DBG:CHIP_RESET st=(\d+) VAL=(0x[0-9A-Fa-f]+) HAD_PSM_RESTART=(\d+)", line)
    if m:
        st, val, had_psm = int(m.group(1)), m.group(2).upper(), int(m.group(3))
        summary["CHIP_RESET"] = f"{val} (HAD_PSM={had_psm})"
        tag = badge("OK", GREEN) if (st == 0 and had_psm == 1) else badge("WARN", YELLOW)
        if st != 0:
            tag = badge("ERR", RED)
        return tag, f"CHIP_RESET st={st} VAL={BOLD}{CYAN}{val}{RESET} {DIM}(HAD_PSM_RESTART={had_psm}){RESET}"



    m = re.match(r"DBG:BOOTROM st=(\d+) VAL=(0x[0-9A-Fa-f]+)", line)
    if m:
        st, val = int(m.group(1)), m.group(2).upper()
        summary["BootROM"] = val
        tag = badge("OK", GREEN) if st == 0 else badge("ERR", RED)
        return tag, f"BootROM[0x10] st={st} VAL={BOLD}{CYAN}{val}{RESET} {DIM}(RP2040 ROM magic){RESET}"

    m = re.match(r"DBG:HALT st_w=(\d+) st_r=(\d+) DHCSR=(0x[0-9A-Fa-f]+)", line)
    if m:
        st_w, st_r, val = int(m.group(1)), int(m.group(2)), m.group(3).upper()
        summary["DHCSR Halt"] = val
        halted = (int(val, 16) & (1 << 17)) != 0
        tag = badge("HALT", YELLOW) if (st_w == 0 and st_r == 0 and halted) else badge("ERR", RED)
        return tag, f"Core 0 DHCSR={BOLD}{YELLOW}{val}{RESET} {DIM}(S_HALT={'1' if halted else '0'}){RESET}"
    m = re.match(r"DBG:DLPIDR_C([01]) st=(\d+) VAL=(0x[0-9A-Fa-f]+)", line)
    if m:
        core, st, raw = m.group(1), int(m.group(2)), m.group(3)
        val_int = int(raw, 16)
        val = f"0x{val_int:08X}"
        expected = 0x10000001 if core == "1" else 0x00000001
        tinst = (val_int >> 28) & 0xF
        summary[f"C{core} DLPIDR"] = val
        tag = badge("DP", CYAN) if (st == 0 and val_int == expected) else badge("ERR", RED)
        return tag, f"Core {core} DLPIDR={BOLD}{CYAN}{val}{RESET} {DIM}(TINSTANCE={tinst}){RESET}"
   
    m = re.match(r"DBG:HALT_C([01]) st=(\d+)/(\d+) DHCSR=(0x[0-9A-Fa-f]+)", line)
    if m:
        core, s1, s2, val = m.group(1), int(m.group(2)), int(m.group(3)), m.group(4).upper()
        summary[f"C{core} Halt"] = val
        halted = (int(val, 16) & (1 << 17)) != 0
        tag = badge("HALT", YELLOW) if (s1 == 0 and s2 == 0 and halted) else badge("ERR", RED)
        return tag, f"Core {core} DHCSR={BOLD}{YELLOW}{val}{RESET} {DIM}(S_HALT={'1' if halted else '0'}){RESET}"

    m = re.match(r"DBG:RESUME_C([01]) st=(\d+)/(\d+) DHCSR=(0x[0-9A-Fa-f]+)", line)
    if m:
        core, s1, s2, val = m.group(1), int(m.group(2)), int(m.group(3)), m.group(4).upper()
        summary[f"C{core} Resume"] = val
        running = (int(val, 16) & (1 << 17)) == 0
        tag = badge("RUN", GREEN) if (s1 == 0 and s2 == 0 and running) else badge("ERR", RED)
        return tag, f"Core {core} DHCSR={BOLD}{GREEN}{val}{RESET} {DIM}(S_HALT={'0' if running else '1'}){RESET}"
    m = re.match(r"DBG:RESUME st=(\d+)/(\d+)/(\d+) DHCSR=(0x[0-9A-Fa-f]+)", line)
    if m:
        val = m.group(4).upper()
        summary["DHCSR Resume"] = val
        running = (int(val, 16) & (1 << 17)) == 0
        tag = badge("RUN", GREEN) if running else badge("ERR", RED)
        return tag, f"Core 0 DHCSR={BOLD}{GREEN}{val}{RESET} {DIM}(S_HALT={'0' if running else '1'}){RESET}"
    m = re.match(r"DBG:XIP_SSI mode=(\w+) prev=(\d+) ssienr=(0x[0-9A-Fa-f]+) st=(\d+)", line)
    if m:
        mode, prev, raw, st = m.group(1), int(m.group(2)), m.group(3), int(m.group(4))
        val = f"0x{int(raw, 16):08X}"
        summary["XIP Mode"] = f"{mode} (prev={prev}, {val})"
        tag = badge("XIP", CYAN) if (st == 0 and (int(raw, 16) & 1)) else badge("ERR", RED)
        return tag, f"XIP_SSI mode={BOLD}{mode}{RESET} prev={prev} SSIENR={BOLD}{CYAN}{val}{RESET} st={st}"

    m = re.match(r"DBG:FLASH_BOOT2 w0=(0x[0-9A-Fa-f]+) crc=(0x[0-9A-Fa-f]+)", line)
    if m:
        w0 = f"0x{int(m.group(1), 16):08X}"
        crc = f"0x{int(m.group(2), 16):08X}"
        summary["Boot2 w0"] = w0
        summary["Boot2 CRC"] = crc
        return badge("FLSH", CYAN), f"Flash[0x13000000] w0={BOLD}{CYAN}{w0}{RESET} CRC32={BOLD}{CYAN}{crc}{RESET}"

    m = re.match(r"DBG:FLASH_VTOR msp=(0x[0-9A-Fa-f]+) rst=(0x[0-9A-Fa-f]+)", line)
    if m:
        msp_i, rst_i = int(m.group(1), 16), int(m.group(2), 16)
        msp, rst = f"0x{msp_i:08X}", f"0x{rst_i:08X}"
        summary["App MSP"] = msp
        summary["Reset_Hdl"] = rst
        ok_v = (0x20000000 <= msp_i <= 0x20042000) and (0x10000100 <= rst_i < 0x10200000) and (rst_i & 1)
        tag = badge("FLSH", GREEN) if ok_v else badge("WARN", YELLOW)
        color = GREEN if ok_v else YELLOW
        return tag, f"VTOR[0x13000100] MSP={BOLD}{color}{msp}{RESET} Reset={BOLD}{color}{rst}{RESET} {DIM}(Thumb){RESET}"

    m = re.match(r"DBG:FLASH_WARN boot2=(\d+) msp=(\d+) rst=(\d+)", line)
    if m:
        b2, msp_ok, rst_ok = int(m.group(1)), int(m.group(2)), int(m.group(3))
        summary["Flash Warn"] = f"boot2={b2} msp={msp_ok} rst={rst_ok}"
        return badge("WARN", YELLOW), f"Cabecalho fora do padrao (boot2={b2} msp={msp_ok} rst={rst_ok}), seguindo dump"
    m = re.match(r"DBG:SAFE_READ locked=(\d+) lut=([0-9A-Za-z._-]+)", line)
    if m:
        locked, lut = int(m.group(1)), m.group(2)
        summary["Safe-Read"] = f"locked={locked} (LUT v{lut})"
        tag = badge("LOCK", GREEN) if locked == 1 else badge("ERR", RED)
        return tag, f"Safe-Read locked={locked} {DIM}(LUT v{lut}){RESET}"

    if line == "DBG:TARGET_UNCONTAINED":
        summary["Containment"] = "TARGET UNCONTAINED"
        return badge("WARN", RED), f"{RED}TARGET UNCONTAINED (RUN mantido em Hi-Z){RESET}"

    m = re.match(r"DBG:ERR code=([A-Za-z0-9]+) sev=([A-Z]+) act=([A-Z]+) lut=([0-9A-Za-z._-]+)", line)
    if m:
        code, sev_str, act_str, lut = m.group(1), m.group(2), m.group(3), m.group(4)
        summary["Error"] = f"{code} ({act_str}, LUT v{lut})"
        color = YELLOW if act_str in ("RETRY", "WARN") else RED
        tag = badge("WARN", YELLOW) if act_str in ("RETRY", "WARN") else badge("ERR", RED)
        return tag, f"Policy {BOLD}{color}{code}{RESET} sev={sev_str} act={act_str} {DIM}(LUT v{lut}){RESET}"

    m = re.match(r"DBG:BLK1K st=(\d+) us=(\d+) match=(\d+)", line)
    if m:
        st, us, match = int(m.group(1)), int(m.group(2)), int(m.group(3))
        ms = us / 1000.0
        kbs = (1000.0 / ms) if ms > 0 else 0.0
        summary["1 KB Block"] = f"{ms:.1f} ms ({kbs:.1f} KB/s)"
        tag = badge("BLK", GREEN) if (st == 0 and match == 1) else badge("ERR", RED)
        return tag, f"Bloco 1 KB st={st} tempo={BOLD}{CYAN}{ms:.1f} ms{RESET} ({kbs:.1f} KB/s) match={'OK' if match else 'FAIL'}"


    if line == "C000":
        return badge("ACK", GREEN), f"Canal USB CDC pronto {DIM}(C000){RESET}"
    if line.endswith("_OK") or line == "DBG:SWD_MODE":
        return badge("OK", GREEN), f"{GREEN}{line}{RESET}"
    if line.endswith("_FAIL") or line == "F003":
        return badge("FAIL", RED), f"{RED}{line}{RESET}"
    return badge("INFO", DIM), line


def print_summary(summary, elapsed_s, ok):
    status = f"{BOLD}{GREEN}VALIDADO{RESET}" if ok else f"{BOLD}{RED}FALHA{RESET}"
    print(f"\n{BOLD}{CYAN}{'─' * 58}{RESET}")
    print(f"  {BOLD}Resumo da Sessao{RESET}  |  Status: {status}  |  Tempo: {elapsed_s:.2f}s")
    print(f"{BOLD}{CYAN}{'─' * 58}{RESET}")
    for key, val in summary.items():
        print(f"  {DIM}{key:<14}{RESET} {BOLD}{val}{RESET}")
    print(f"{BOLD}{CYAN}{'─' * 58}{RESET}\n")

def badge(text, color):
    label = f"[{text}]"
    return f"{BOLD}{color}{label:<6}{RESET}"

def main():
    parser = argparse.ArgumentParser(description="Dolos SWD Probe Host CLI")
    parser.add_argument("--port", help="Porta serial (padrao: primeiro /dev/ttyACM*)")
    parser.add_argument("--raw", action="store_true", help="Exibe linhas cruas sem formatacao")
    args = parser.parse_args()

    ports = [args.port] if args.port else sorted(glob.glob("/dev/ttyACM*"))
    if not ports:
        print(f"{badge('ERR', RED)} Nenhuma sonda encontrada em /dev/ttyACM*")
        sys.exit(1)
    port = ports[0]

    try:
        ser = serial.Serial(port, 115200, timeout=10)
    except Exception as exc:
        print(f"{badge('ERR', RED)} Falha ao abrir {port}: {exc}")
        sys.exit(1)

    magic = 0xAA
    cmd_start_session = 0x04
    arg = 0x00
    checksum = magic ^ cmd_start_session ^ arg
    packet = bytes([magic, cmd_start_session, arg, checksum])

    print(f"\n{BOLD}{CYAN}╔════════════════════════════════════════════════════════╗{RESET}")
    print(f"{BOLD}{CYAN}║{RESET}  {BOLD}DOLOS SWD PROBE{RESET}  {DIM}Bare-Metal Acquisition Host CLI{RESET}      {BOLD}{CYAN}║{RESET}")
    print(f"{BOLD}{CYAN}╚════════════════════════════════════════════════════════╝{RESET}")
    print(f"  Porta : {BOLD}{port}{RESET}   Pacote: {DIM}{packet.hex(' ').upper()}{RESET}\n")

    t0 = time.monotonic()
    ser.write(packet)
    ser.flush()

    summary = {}
    ok = False
    err_term_re = re.compile(r"^DBG:ERR code=[A-Za-z0-9]+ sev=[A-Z]+ act=([A-Z]+) lut=[0-9A-Za-z._-]+$")

    try:
        while True:
            raw_line = ser.readline()
            if not raw_line:
                print(f"{badge('TIMEOUT', RED)} Sem resposta da sonda.")
                break

            line = raw_line.decode(errors="ignore").strip()
            if not line:
                continue

            dt_ms = (time.monotonic() - t0) * 1000.0
            if args.raw:
                print(f"+{dt_ms:07.1f} ms | {line}")
            else:
                tag, formatted = decode_line(line, summary)
                print(f"  {DIM}+{dt_ms:07.1f} ms{RESET}  {tag}  {formatted}")
            if line == "DBG:SESSION_OK":
                ok = True
                break
            m_err = err_term_re.match(line)
            if m_err and m_err.group(1) in ("ABORT", "FATAL"):
                break
            if line == "F003":
                break
    except KeyboardInterrupt:
        print(f"\n{badge('STOP', YELLOW)} Sessao interrompida pelo usuario.")
    finally:
        ser.close()
        print_summary(summary, time.monotonic() - t0, ok)


if __name__ == "__main__":
    main()