import serial
import glob
import sys

ports = glob.glob('/dev/ttyACM*')
if not ports:
    print("Erro: Nenhuma sonda Pico H encontrada em /dev/ttyACM*")
    sys.exit(1)
port = ports[0]

try:
    ser = serial.Serial(port, 115200, timeout=10)
except Exception as e:
    print(f"Erro ao abrir a porta {port}: {e}")
    sys.exit(1)

magic = 0xAA
cmd_start_session = 0x04
arg = 0x0
checksum = magic ^ cmd_start_session ^ arg
packet = bytes([magic, cmd_start_session, arg, checksum])

print(f"Enviando comando para a sonda ({port}): {[hex(x) for x in packet]}")
ser.write(packet)
ser.flush()
print("Comando enviado, aguardando telemetria e resposta...\n")

try:
    while True:
        raw_line = ser.readline()
        if not raw_line:
            print("Tempo limite esgotado (Timeout) aguardando o IDCODE.")
            break

        response = raw_line.decode(errors="ignore").strip()
        print(f"[Sonda] -> {response}")

        if "DBG:RESUME_OK" in response:
          print("\nSUCESSO: Fase 3 validada (DAP, MEM-AP, Halt e Resume do Core 0)!")
          break

        elif any(err in response for err in ("DBG:IDCODE_FAIL", "DBG:DP_PWR_FAIL", "DBG:MEM_FAIL", "DBG:HALT_FAIL", "DBG:RESUME_FAIL")):
          print("\nERRO: Falha durante a sequência SWD/DAP/Halt.")
          break

except KeyboardInterrupt:
    print("\nComunicação encerrada pelo usuário.")
except Exception as e:
    print(f"\nErro durante a leitura: {e}")
finally:
    ser.close()
    print("Porta serial fechada.")
