#!/usr/bin/env python3
"""Junta os logs do benchmark em tabelas CSV.

Uso: python tools/summarize.py logs results

Gera em results/:
  resumo.csv       uma linha por combinacao (modelo, quantizacao, backend) com as metricas principais
  latencia.csv     todas as linhas #M,LAT
  energia.csv      todas as linhas #M,PWR
  operadores.csv   perfil por operador (#M,OP)
  memoria.csv      todas as linhas #M,MEM
  selftest.csv     todas as linhas #M,SELFTEST
"""
import csv
import glob
import os
import statistics
import sys


def parse_line(line):
    parts = line.strip().split(",")
    kind = parts[1]
    fields = {}
    for p in parts[2:]:
        if "=" in p:
            k, v = p.split("=", 1)
            fields[k] = v
    return kind, fields


def num(v):
    try:
        return float(v)
    except (TypeError, ValueError):
        return None


def mean_of(rows, key):
    vals = [num(r.get(key)) for r in rows]
    vals = [v for v in vals if v is not None]
    return statistics.mean(vals) if vals else None


def std_of(rows, key):
    vals = [num(r.get(key)) for r in rows]
    vals = [v for v in vals if v is not None]
    return statistics.stdev(vals) if len(vals) > 1 else None


def write_csv(path, rows):
    if not rows:
        return
    keys = []
    for r in rows:
        for k in r:
            if k not in keys:
                keys.append(k)
    with open(path, "w", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, fieldnames=keys)
        w.writeheader()
        w.writerows(rows)


def main(log_dir, out_dir):
    os.makedirs(out_dir, exist_ok=True)
    tables = {k: [] for k in ["LAT", "PWR", "OP", "MEM", "SELFTEST"]}
    summary = []
    for path in sorted(glob.glob(os.path.join(log_dir, "*.log"))):
        run = os.path.splitext(os.path.basename(path))[0]
        info, by_kind = {}, {}
        for line in open(path, encoding="utf-8", errors="replace"):
            if not line.startswith("#M,"):
                continue
            kind, fields = parse_line(line)
            if kind == "INFO":
                info.update(fields)
                continue
            by_kind.setdefault(kind, []).append(fields)
        base = {"run": run, "model": info.get("model"), "quant": info.get("quant"),
                "backend": info.get("backend")}
        for kind in tables:
            for fields in by_kind.get(kind, []):
                tables[kind].append({**base, **fields})

        lat = {r.get("what"): r for r in by_kind.get("LAT", [])}
        pwr = by_kind.get("PWR", [])
        idle = [r for r in pwr if r.get("phase") == "idle"]
        cont = [r for r in pwr if r.get("phase") == "continuous"]
        per = [r for r in pwr if r.get("phase") == "periodic"]
        cpu = by_kind.get("CPU", [])
        mem = {r.get("stage"): r for r in by_kind.get("MEM", [])}
        st = (by_kind.get("SELFTEST_SUMMARY") or [{}])[0]
        done = (by_kind.get("DONE") or [{}])[0]
        inv, e2e = lat.get("invoke", {}), lat.get("quant+invoke+dequant", {})
        summary.append({
            **base,
            "model_bytes": info.get("model_bytes"), "model_location": info.get("model_location"),
            "selftest_all_pass": st.get("all_pass"), "selftest_correct": st.get("correct"),
            "selftest_cases": st.get("cases"),
            "invoke_mean_us": inv.get("mean_us"), "invoke_std_us": inv.get("std_us"),
            "invoke_p50_us": inv.get("p50_us"), "invoke_p95_us": inv.get("p95_us"),
            "invoke_mean_cycles": inv.get("mean_cycles"),
            "e2e_mean_us": e2e.get("mean_us"), "e2e_std_us": e2e.get("std_us"),
            "arena_used": (mem.get("after_alloc") or {}).get("arena_used"),
            "heap_internal_min_free": (mem.get("end") or {}).get("heap_internal_min_free"),
            "idle_mw": mean_of(idle, "p_mw"), "idle_mw_std": std_of(idle, "p_mw"),
            "continuous_mw": mean_of(cont, "p_mw"),
            "energy_per_inf_uj": mean_of(cont, "energy_per_inf_uj"),
            "energy_per_inf_uj_std": std_of(cont, "energy_per_inf_uj"),
            "net_energy_per_inf_uj": mean_of(cont, "net_energy_per_inf_uj"),
            "periodic_hz": info.get("periodic_hz"), "periodic_mw": mean_of(per, "p_mw"),
            "cpu_load_pct": mean_of(cpu, "cpu_load_pct"),
            "done_ok": done.get("ok"),
        })

    write_csv(os.path.join(out_dir, "resumo.csv"), summary)
    names = {"LAT": "latencia", "PWR": "energia", "OP": "operadores", "MEM": "memoria",
             "SELFTEST": "selftest"}
    for kind, rows in tables.items():
        write_csv(os.path.join(out_dir, f"{names[kind]}.csv"), rows)
    print(f"{len(summary)} rodadas resumidas em {out_dir}/")
    for s in summary:
        print(f"  {s['run']:<18} invoke={s['invoke_mean_us']} us  energia/inf={s['energy_per_inf_uj']} uJ"
              f"  selftest={s['selftest_all_pass']}  ok={s['done_ok']}")


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else "logs", sys.argv[2] if len(sys.argv) > 2 else "results")
