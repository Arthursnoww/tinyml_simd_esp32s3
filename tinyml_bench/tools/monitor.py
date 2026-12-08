#!/usr/bin/env python3
"""Monitor do benchmark: le a serial ao vivo e mostra cada fase como tabela no terminal.

Uso:
  python tools/monitor.py /dev/ttyUSB0                 # ao vivo (Ctrl+C para sair)
  python tools/monitor.py /dev/ttyUSB0 -o logs/x.log   # ao vivo e salvando o log
  python tools/monitor.py logs/mw_ptq_simd.log         # revisar um log ja gravado
  python tools/monitor.py /dev/ttyUSB0 -o logs/x.log --exit-on-done   # sai no fim da rodada

So precisa do pyserial (ja vem no ambiente do ESP-IDF). Sem cores com --no-color.
"""
import argparse
import os
import sys
import time

USE_COLOR = sys.stdout.isatty()


def c(text, code):
    return f"\033[{code}m{text}\033[0m" if USE_COLOR else str(text)


def bold(t): return c(t, "1")
def green(t): return c(t, "32")
def red(t): return c(t, "31")
def dim(t): return c(t, "2")
def cyan(t): return c(t, "36")


def parse(line):
    parts = line.strip().split(",")
    fields = {}
    for p in parts[2:]:
        if "=" in p:
            k, v = p.split("=", 1)
            fields[k] = v
    return parts[1], fields


def f(v, nd=1):
    try:
        return f"{float(v):,.{nd}f}".replace(",", "X").replace(".", ",").replace("X", ".")
    except (TypeError, ValueError):
        return "-" if v is None else str(v)


def table(title, headers, rows, align=None):
    if not rows:
        return
    align = align or ["<"] + [">"] * (len(headers) - 1)
    cols = [[str(h)] + [str(r[i]) for r in rows] for i, h in enumerate(headers)]
    width = [max(len(_strip(x)) for x in col) for col in cols]

    def fmt_row(vals):
        out = []
        for v, w, a in zip(vals, width, align):
            pad = w - len(_strip(str(v)))
            out.append(str(v) + " " * pad if a == "<" else " " * pad + str(v))
        return "│ " + " │ ".join(out) + " │"

    line = lambda l, m, r: l + m.join("─" * (w + 2) for w in width) + r
    print()
    print(bold(cyan(title)))
    print(line("┌", "┬", "┐"))
    print(fmt_row([bold(h) for h in headers]))
    print(line("├", "┼", "┤"))
    for r in rows:
        print(fmt_row(r))
    print(line("└", "┴", "┘"))
    sys.stdout.flush()


def _strip(s):
    import re
    return re.sub(r"\033\[[0-9;]*m", "", s)


class Monitor:
    def __init__(self):
        self.reset()

    def reset(self):
        self.info, self.ops, self.selftest, self.lat = {}, [], [], []
        self.pwr, self.cpu, self.mem = [], [], {}
        self.t0 = time.time()

    def feed(self, line):
        if not line.startswith("#M,"):
            return
        kind, d = parse(line)
        if kind == "WAIT":
            self.reset()
            print(dim(f"\n… placa iniciando (espera de {d.get('ms')} ms)"))
        elif kind == "INFO":
            self.info.update(d)
            if "model" in d:
                print()
                print(bold("═" * 72))
                print(bold(f"  {d['model']}  |  {d['quant']}  |  {d['backend']}"))
                print(f"  modelo {f(int(d['model_bytes']) / 1024)} KB · arena {d['arena_kb']} KB · "
                      f"entrada {d['input_type']}[{d['input_size']}] · {d['classes']} classes · "
                      f"CPU {d['cpu_mhz']} MHz · IDF {d['idf']} · energia: {d['power']}")
                print(bold("═" * 72))
            if "model_location" in d:
                print(dim(f"  modelo lido da {d['model_location']}"))
        elif kind == "OP":
            self.ops.append(d)
        elif kind == "OP_TOTAL":
            rows = [[o["idx"], o["op"], f(o["avg_us"]), f(o["share_pct"]) + " %",
                     _bar(float(o["share_pct"]))] for o in self.ops]
            rows.append([" ", bold("TOTAL"), bold(f(d["avg_us"])), "100 %", ""])
            table("Perfil por operador (média por inferência)", ["#", "operador", "µs", "parcela", ""],
                  rows, ["<", "<", ">", ">", "<"])
        elif kind == "QPARAMS":
            print(dim(f"  quantização: entrada scale={d['in_scale']} zp={d['in_zp']} · "
                      f"saída scale={d['out_scale']} zp={d['out_zp']}"))
        elif kind == "SELFTEST":
            self.selftest.append(d)
        elif kind == "SELFTEST_SUMMARY":
            rows = [[s["case"], s["expected"], s["pred"], f(s["p_pred"], 3), s["max_diff_lsb"],
                     green("ok") if s["pass"] == "1" else red("FALHOU")] for s in self.selftest]
            table("Auto-teste (saída int8 x notebook)", ["vetor", "esperado", "previsto", "prob.",
                                                         "dif. LSB", ""], rows,
                  ["<", "<", "<", ">", ">", "<"])
            ok = d["all_pass"] == "1"
            msg = (green("✔ igual ao notebook em todos os vetores") if ok
                   else red("✘ DIVERGENTE: não use os números desta rodada"))
            print(f"  {msg} · acertos {d['correct']}/{d['cases']}")
        elif kind == "LAT":
            self.lat.append(d)
            if len(self.lat) == 2:
                rows = [[x["what"], x["n"], f(x["mean_us"]), f(x["std_us"]), f(x["min_us"], 0),
                         f(x["p50_us"], 0), f(x["p95_us"], 0), f(x["p99_us"], 0), f(x["max_us"], 0),
                         f(float(x["mean_us"]) / 1000, 3)] for x in self.lat]
                table("Latência (µs)", ["medida", "n", "média", "desvio", "mín", "p50", "p95", "p99",
                                        "máx", "média ms"], rows)
        elif kind == "PWR":
            self.pwr.append(d)
            print(dim(f"  energia rep {d['rep']} · {d['phase']:<10} {f(d['p_mw'])} mW"
                      + (f" · {f(d['energy_per_inf_uj'])} µJ/inf" if "energy_per_inf_uj" in d else "")))
        elif kind == "CPU":
            self.cpu.append(d)
            print(dim(f"  CPU rep {d['rep']} · {f(d['cpu_load_pct'], 2)} % a {d['target_hz']} Hz"))
        elif kind == "MEM":
            self.mem[d["stage"]] = d
        elif kind == "ERROR":
            print(red(bold(f"\n✘ ERRO: {d.get('msg')}")))
        elif kind == "DONE":
            self.final(d)

    def final(self, d):
        if self.pwr:
            rows = []
            for p in self.pwr:
                rows.append([p["rep"], p["phase"], f(p["v"], 3), f(p["i_ma"], 2), f(p["p_mw"]),
                             f(p["p_std_mw"]), p["samples"],
                             f(p.get("inf_per_s"), 2) if "inf_per_s" in p else "",
                             f(p.get("energy_per_inf_uj")) if "energy_per_inf_uj" in p else "",
                             f(p.get("net_energy_per_inf_uj")) if "net_energy_per_inf_uj" in p else ""])
            table("Energia (por janela)", ["rep", "fase", "V", "mA", "mW", "desvio mW", "amostras",
                                           "inf/s", "µJ/inf", "µJ/inf líq."], rows,
                  [">", "<"] + [">"] * 8)
            avg = {}
            for phase in ("idle", "continuous", "periodic"):
                ps = [p for p in self.pwr if p["phase"] == phase]
                if ps:
                    m = lambda k: sum(float(p[k]) for p in ps if k in p) / len(ps)
                    avg[phase] = {"p": m("p_mw"),
                                  "e": m("energy_per_inf_uj") if "energy_per_inf_uj" in ps[0] else None,
                                  "n": m("net_energy_per_inf_uj") if "net_energy_per_inf_uj" in ps[0] else None}
            rows = [[ph, f(a["p"]), f(a["e"]) if a["e"] is not None else "",
                     f(a["n"]) if a["n"] is not None else ""] for ph, a in avg.items()]
            table("Energia (média das repetições)", ["fase", "mW", "µJ/inf", "µJ/inf líquida"], rows)
        if self.cpu:
            rows = [[x["rep"], x["target_hz"], f(x["achieved_hz"], 2), f(x["cpu_load_pct"], 2) + " %",
                     x["overruns"]] for x in self.cpu]
            table("Carga de CPU na taxa da aplicação", ["rep", "alvo Hz", "obtido Hz", "CPU", "atrasos"],
                  rows, [">"] * 5)
        if self.mem:
            rows = [[st, f(int(m["heap_internal_free"]) / 1024), f(int(m["heap_internal_min_free"]) / 1024),
                     f(int(m["heap_internal_largest_block"]) / 1024), f(int(m["arena_used"]) / 1024),
                     f(int(m["arena_bytes"]) / 1024)] for st, m in self.mem.items()]
            table("Memória (KB)", ["etapa", "heap livre", "heap mín.", "maior bloco", "arena usada",
                                   "arena total"], rows)
        inv = next((x for x in self.lat if x["what"] == "invoke"), None)
        cont = [p for p in self.pwr if p["phase"] == "continuous"]
        print()
        print(bold("─" * 72))
        line = f"  RESUMO  {self.info.get('model')} · {self.info.get('quant')} · {self.info.get('backend')}"
        if inv:
            line += f"  |  invoke {f(inv['mean_us'])} µs"
        if cont:
            e = sum(float(p["net_energy_per_inf_uj"]) for p in cont) / len(cont)
            line += f"  |  {f(e)} µJ/inf líquida"
        print(bold(line))
        ok = d.get("ok") == "1"
        print("  " + (green("✔ rodada concluída") if ok else red("✘ rodada com erro")) +
              dim(f" em {time.time() - self.t0:.0f} s"))
        print(bold("─" * 72))


def _bar(pct, width=20):
    n = int(round(pct / 100 * width))
    return "█" * n + dim("·" * (width - n))


def main():
    global USE_COLOR
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("fonte", help="porta serial (/dev/ttyUSB0, COM5) ou arquivo de log")
    ap.add_argument("-o", "--out", help="salvar o log bruto neste arquivo")
    ap.add_argument("-b", "--baud", type=int, default=115200)
    ap.add_argument("--raw", action="store_true", help="mostrar também as linhas que não são #M")
    ap.add_argument("--no-color", action="store_true")
    ap.add_argument("--exit-on-done", action="store_true", help="sair ao fim da rodada (#M,DONE)")
    args = ap.parse_args()
    if args.no_color:
        USE_COLOR = False
    mon = Monitor()

    if os.path.isfile(args.fonte):  # revisar um log gravado
        for line in open(args.fonte, encoding="utf-8", errors="replace"):
            mon.feed(line.rstrip("\n"))
        return

    import serial  # pyserial
    out = open(args.out, "w", encoding="utf-8") if args.out else None
    ser = None
    print(dim(f"abrindo {args.fonte} … (Ctrl+C para sair)"))
    try:
        buf = b""
        while True:
            if ser is None:
                try:
                    ser = serial.Serial(args.fonte, args.baud, timeout=0.5)
                except serial.SerialException:
                    time.sleep(0.5)  # a porta some por um instante no reset
                    continue
            try:
                chunk = ser.read(4096)
            except serial.SerialException:
                ser = None
                continue
            if not chunk:
                continue
            buf += chunk
            *lines, buf = buf.split(b"\n")
            for raw in lines:
                line = raw.decode("utf-8", errors="replace").rstrip("\r")
                if out:
                    out.write(line + "\n")
                    out.flush()
                if args.raw and not line.startswith("#M,"):
                    print(dim(line))
                mon.feed(line)
                if args.exit_on_done and line.startswith("#M,DONE"):
                    return
    except KeyboardInterrupt:
        print()
    finally:
        if out:
            out.close()
            print(dim(f"log salvo em {args.out}"))


if __name__ == "__main__":
    main()
