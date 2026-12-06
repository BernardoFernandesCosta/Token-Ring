#!/usr/bin/env python3
import csv
import glob
import os
import statistics
from collections import defaultdict
import matplotlib.pyplot as plt

CHART_DIR = "results/charts"
os.makedirs(CHART_DIR, exist_ok=True)

def load_all_summaries():
    rows = []
    for path in sorted(glob.glob("results/*/summary.csv")):
        with open(path, newline="") as f:
            r = next(csv.DictReader(f))
            r["_dir"] = os.path.dirname(path)
            rows.append(r)
    return rows

def load_intervals(run_dir):
    events_path = os.path.join(run_dir, "events.csv")
    starts = {}
    intervals = []
    with open(events_path, newline="") as f:
        for row in csv.DictReader(f):
            key = (int(row["node_id"]), int(row["client_id"]), int(row["req_seq"]))
            t = float(row["rel_ms"])
            if row["event"] == "BEGIN":
                starts[key] = t
            elif row["event"] == "END" and key in starts:
                intervals.append((starts[key], max(t - starts[key], 1.0), int(row["node_id"])))
                del starts[key]
    return intervals

def plot_gantt_comparison(rows):
    cont = next((r for r in rows if r["exp_type"] == "contention_5"), None)
    nosync = next((r for r in rows if r["exp_type"] == "nosync"), None)
    if not (cont and nosync):
        return

    fig, axes = plt.subplots(2, 1, figsize=(11, 6.5), sharex=False)
    colors = plt.cm.tab10.colors

    for ax, run, title in [
        (axes[0], cont, "Alta Contenção COM Token Ring (0 sobreposições — Exclusão Mútua)"),
        (axes[1], nosync, "Alta Contenção SEM Sincronização (Sobreposições simultâneas em R)")
    ]:
        intervals = load_intervals(run["_dir"])[:25]
        for start, dur, nid in intervals:
            ax.barh(y=nid, width=dur, left=start, height=0.6,
                    color=colors[nid % 10], edgecolor="black", alpha=0.88)
        ax.set_yticks(range(int(run["num_nodes"])))
        ax.set_yticklabels([f"Nó P{i}" for i in range(int(run["num_nodes"]))])
        ax.set_title(title, fontweight="bold")
        ax.set_xlabel("Tempo decorrido (ms)")
        ax.grid(axis="x", linestyle="--", alpha=0.5)

    plt.tight_layout()
    plt.savefig(os.path.join(CHART_DIR, "1_gantt_mutex_vs_nosync.png"), dpi=160)
    plt.close()

def plot_semaphore_gantt(rows):
    sem2 = next((r for r in rows if r["exp_type"] == "semaphore_k2"), None)
    sem3 = next((r for r in rows if r["exp_type"] == "semaphore_k3"), None)
    targets = [(r, f"Semáforo Distribuído (K={r['max_permits']} permissões simultâneas)") for r in [sem2, sem3] if r]
    if not targets:
        return

    fig, axes = plt.subplots(len(targets), 1, figsize=(11, 3.5 * len(targets)))
    if len(targets) == 1:
        axes = [axes]
    colors = plt.cm.tab10.colors

    for ax, (run, title) in zip(axes, targets):
        intervals = load_intervals(run["_dir"])[:30]
        for start, dur, nid in intervals:
            ax.barh(y=nid, width=dur, left=start, height=0.6,
                    color=colors[nid % 10], edgecolor="black", alpha=0.88)
        ax.set_yticks(range(int(run["num_nodes"])))
        ax.set_yticklabels([f"Nó P{i}" for i in range(int(run["num_nodes"]))])
        ax.set_title(f"{title} | Pico observado: {run['max_active_observed']}/{run['max_permits']} | Violações: {run['total_violations']}", fontweight="bold")
        ax.set_xlabel("Tempo decorrido (ms)")
        ax.grid(axis="x", linestyle="--", alpha=0.5)

    plt.tight_layout()
    plt.savefig(os.path.join(CHART_DIR, "2_gantt_semaforo_k2_k3.png"), dpi=160)
    plt.close()

def plot_message_cost(grouped):
    order = [
        ("normal_5", "Carga Normal\n(5 nós)"),
        ("unequal_5", "Carga Desigual\n(5 nós)"),
        ("contention_5", "Alta Contenção\n(5 nós)"),
        ("contention_10", "Alta Contenção\n(10 nós)")
    ]
    labels, proto_vals, instr_vals = [], [], []
    for key, label in order:
        if key in grouped:
            labels.append(label)
            proto_vals.append(statistics.mean(float(r["msgs_per_entry"]) for r in grouped[key]))
            instr_vals.append(2.0)

    if not labels:
        return

    x = range(len(labels))
    w = 0.35
    fig, ax = plt.subplots(figsize=(9.5, 5))
    b1 = ax.bar([i - w/2 for i in x], proto_vals, width=w, label="Protocolo (Tokens / entrada)", color="#2b6cb0")
    ax.bar([i + w/2 for i in x], instr_vals, width=w, label="Instrumentação (BEGIN+END / entrada)", color="#a0aec0")
    ax.axhline(1.0, color="#e53e3e", linestyle="--", linewidth=1.5, label="Limite Teórico sob Saturação (1 msg/entrada)")

    for bar in b1:
        h = bar.get_height()
        ax.text(bar.get_x() + bar.get_width()/2, h + 0.3, f"{h:.2f}", ha="center", va="bottom", fontweight="bold")

    ax.set_xticks(list(x))
    ax.set_xticklabels(labels)
    ax.set_ylabel("Mensagens médias por acesso a R")
    ax.set_title("Custo Teórico vs. Tráfego Observado (Protocolo x Instrumentação)", fontweight="bold")
    ax.legend()
    ax.grid(axis="y", linestyle="--", alpha=0.5)

    plt.tight_layout()
    plt.savefig(os.path.join(CHART_DIR, "3_custo_teorico_vs_observado.png"), dpi=160)
    plt.close()

def plot_scalability(grouped):
    if "contention_5" not in grouped or "contention_10" not in grouped:
        return

    w5 = statistics.mean(float(r["avg_median_wait_ms"]) for r in grouped["contention_5"])
    w10 = statistics.mean(float(r["avg_median_wait_ms"]) for r in grouped["contention_10"])
    m5 = statistics.mean(float(r["msgs_per_entry"]) for r in grouped["contention_5"])
    m10 = statistics.mean(float(r["msgs_per_entry"]) for r in grouped["contention_10"])

    fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(10, 4.5))

    ax1.bar(["5 Nós", "10 Nós"], [w5, w10], color=["#3182ce", "#2b6cb0"], width=0.5)
    ax1.set_title("Espera Mediana (Alta Contenção)", fontweight="bold")
    ax1.set_ylabel("Espera Mediana (ms)")
    ax1.grid(axis="y", linestyle="--", alpha=0.5)
    for i, v in enumerate([w5, w10]):
        ax1.text(i, v + 50, f"{v:.0f} ms", ha="center", fontweight="bold")

    ax2.bar(["5 Nós", "10 Nós"], [m5, m10], color=["#38a169", "#2f855a"], width=0.5)
    ax2.axhline(1.0, color="#e53e3e", linestyle="--", label="Teórico (1.0)")
    ax2.set_title("Mensagens de Token por Entrada", fontweight="bold")
    ax2.set_ylabel("Tokens / Entrada em R")
    ax2.set_ylim(0, max(m5, m10, 2.0) * 1.3)
    ax2.legend()
    ax2.grid(axis="y", linestyle="--", alpha=0.5)
    for i, v in enumerate([m5, m10]):
        ax2.text(i, v + 0.05, f"{v:.2f}", ha="center", fontweight="bold")

    plt.suptitle("Escalabilidade do Token Ring: 5 vs. 10 Processos no Cluster Sync", fontweight="bold")
    plt.tight_layout()
    plt.savefig(os.path.join(CHART_DIR, "4_escalabilidade_5_vs_10_nos.png"), dpi=160)
    plt.close()

def print_markdown_table(grouped):
    print("\n### Tabela Consolidada dos Experimentos (Pronta para Slides / README)\n")
    print("| Cenário | Repetições | Nós | Limite K | Acessos (média) | Violações | Pico Ativos | Tempo Total (s) | Espera Mediana (ms) | Tokens/Entrada |")
    print("| :--- | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: |")
    for key in sorted(grouped.keys()):
        rs = grouped[key]
        reps = len(rs)
        nodes = rs[0]["num_nodes"]
        k = rs[0]["max_permits"]
        acc = statistics.mean(int(r["total_accesses"]) for r in rs)
        viol = sum(int(r["total_violations"]) for r in rs)
        peak = max(int(r["max_active_observed"]) for r in rs)
        tot_t = statistics.mean(float(r["total_time_s"]) for r in rs)
        wait = statistics.mean(float(r["avg_median_wait_ms"]) for r in rs)
        mpe = statistics.mean(float(r["msgs_per_entry"]) for r in rs)
        print(f"| `{key}` | {reps} | {nodes} | {k} | {acc:.0f} | {viol} | {peak}/{k} | {tot_t:.2f} | {wait:.2f} | {mpe:.2f} |")

def main():
    rows = load_all_summaries()
    if not rows:
        print("Nenhum summary.csv encontrado em results/.")
        return

    grouped = defaultdict(list)
    for r in rows:
        grouped[r["exp_type"]].append(r)

    print_markdown_table(grouped)
    plot_gantt_comparison(rows)
    plot_semaphore_gantt(rows)
    plot_message_cost(grouped)
    plot_scalability(grouped)
    print(f"\n📊 Gráficos salvos em: {CHART_DIR}/")

if __name__ == "__main__":
    main()