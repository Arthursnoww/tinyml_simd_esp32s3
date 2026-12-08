#!/usr/bin/env python3
"""Captura a saida serial de uma rodada do benchmark ate a linha #M,DONE.

Uso: python tools/capture.py /dev/ttyACM0 logs/mw_ptq_simd.log [--reset] [--timeout 1800]

O firmware espera alguns segundos antes de comecar (#M,WAIT), entao basta rodar este script
logo depois do `idf.py flash`. Com --reset, o script reinicia a placa pelas linhas DTR/RTS
(funciona nas placas com circuito de auto-reset; na USB nativa do S3 pode nao funcionar,
e nesse caso aperte o botao RESET).
"""
import argparse
import sys
import time

import serial  # pyserial (ja vem no ambiente do ESP-IDF)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("port")
    ap.add_argument("log")
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--timeout", type=float, default=1800, help="segundos ate desistir")
    ap.add_argument("--reset", action="store_true")
    args = ap.parse_args()

    deadline = time.time() + args.timeout
    ser = None
    while ser is None:  # a porta USB some por um instante depois do reset do flash
        try:
            ser = serial.Serial(args.port, args.baud, timeout=1)
        except serial.SerialException:
            if time.time() > deadline:
                sys.exit(f"nao consegui abrir {args.port}")
            time.sleep(0.3)

    if args.reset:
        ser.dtr = False
        ser.rts = True
        time.sleep(0.15)
        ser.rts = False

    ok = False
    seen_start = False
    with open(args.log, "w", encoding="utf-8") as f:
        buf = b""
        while time.time() < deadline:
            chunk = ser.read(4096)
            if not chunk:
                continue
            buf += chunk
            *lines, buf = buf.split(b"\n")
            for raw in lines:
                line = raw.decode("utf-8", errors="replace").rstrip("\r")
                print(line, flush=True)
                if line.startswith("#M,WAIT"):
                    seen_start = True
                    f.seek(0)
                    f.truncate()  # guarda so a rodada mais recente
                f.write(line + "\n")
                f.flush()
                if seen_start and line.startswith("#M,DONE"):
                    ok = True
                    break
            if ok:
                break
    ser.close()
    if not ok:
        sys.exit(f"tempo esgotado sem #M,DONE (log parcial em {args.log})")
    print(f"log salvo em {args.log}")


if __name__ == "__main__":
    main()
