#!/usr/bin/env python3
import csv
import glob
import os
import sys

def verify_run(run_dir):
    events_file = os.path.join(run_dir, "events.csv")
    summary_file = os.path.join(run_dir, "summary.csv")
    nodes_file = os.path.join(run_dir, "nodes_summary.csv")

    if not (os.path.exists(events_file) and os.path.exists(summary_file)):
        return True

    with open(summary_file, newline="") as f:
        summary = next(csv.DictReader(f))

    run_name = summary["run_name"]
    max_permits = int(summary["max_permits"])
    sync_enabled = int(summary["sync_enabled"])

    active = 0
    max_active_calc = 0
    violations = 0
    open_reqs = set()
    completed_reqs = set()
    duplicates = 0

    with open(events_file, newline="") as f:
        for row in csv.DictReader(f):
            ev = row["event"]
            req_key = (int(row["client_id"]), int(row["req_seq"]))

            if ev == "BEGIN":
                if req_key in open_reqs or req_key in completed_reqs:
                    duplicates += 1
                open_reqs.add(req_key)
                active += 1
                if active > max_active_calc:
                    max_active_calc = active
                if active > max_permits:
                    violations += 1
            elif ev == "END":
                if req_key in open_reqs:
                    open_reqs.remove(req_key)
                    completed_reqs.add(req_key)
                active -= 1

    counts = []
    if os.path.exists(nodes_file):
        with open(nodes_file, newline="") as f:
            counts = [int(r["accesses"]) for r in csv.DictReader(f)]
    jain = (sum(counts) ** 2) / (len(counts) * sum(c ** 2 for c in counts)) if counts and sum(counts) > 0 else 0.0

    passed = True
    notes = []

    if sync_enabled == 1:
        if violations > 0:
            passed = False
            notes.append(f"VIOLACOES={violations}")
        if max_permits > 1 and max_active_calc < max_permits:
            notes.append(f"AVISO: pico={max_active_calc} < K={max_permits}")
        elif max_permits > 1:
            notes.append(f"concorrencia real ({max_active_calc}/{max_permits})")
    else:
        if violations == 0:
            passed = False
            notes.append("FALHA: sem sync deveria detectar colisoes!")
        else:
            notes.append(f"colisoes detectadas ({violations}x, pico={max_active_calc})")

    if len(open_reqs) > 0 or duplicates > 0 or active != 0:
        passed = False
        notes.append(f"inconsistencia(abertos={len(open_reqs)}, dup={duplicates}, active={active})")

    status = "✅ PASS" if passed else "❌ FAIL"
    print(f"{status} | {run_name:<22} | K={max_permits} | Reqs={len(completed_reqs):<3} | "
          f"Pico={max_active_calc:<2} | Viol={violations:<2} | Jain={jain:.3f} | {', '.join(notes)}")
    return passed

def main():
    runs = sorted(glob.glob("results/*/summary.csv"))
    if not runs:
        print("Nenhum resultado encontrado em results/. Execute 'make run-all' primeiro.")
        sys.exit(1)

    print("=" * 106)
    print(" AUDITORIA OFFLINE DE PROPRIEDADES (VERIFICADOR INDEPENDENTE)")
    print("=" * 106)
    all_ok = True
    for s in runs:
        ok = verify_run(os.path.dirname(s))
        all_ok = all_ok and ok
    print("=" * 106)
    sys.exit(0 if all_ok else 1)

if __name__ == "__main__":
    main()