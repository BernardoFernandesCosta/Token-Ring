#!/usr/bin/env bash
set -e

mkdir -p results logs
docker compose build

run_5nodes() {
    local run_name=$1 exp_type=$2 sync=$3 k=$4 seed=$5 c0_req=$6 oth_req=$7 c0_min=$8 c0_max=$9 o_min=${10} o_max=${11}
    echo ">>> Executando: $run_name (Seed=$seed, K=$k, Sync=$sync)"
    NUM_NODES=5 NODE4_NEXT_HOST=node0 RUN_NAME="$run_name" EXP_TYPE="$exp_type" \
    SYNC_ENABLED="$sync" NUM_TOKENS="$k" BASE_SEED="$seed" VERBOSE_LOGS=0 \
    C0_REQS="$c0_req" OTHER_REQS="$oth_req" \
    C0_MIN_SLEEP="$c0_min" C0_MAX_SLEEP="$c0_max" MIN_SLEEP_MS="$o_min" MAX_SLEEP_MS="$o_max" \
    docker compose up --exit-code-from observer > "logs/${run_name}.log" 2>&1 || true
    docker compose down --remove-orphans >/dev/null 2>&1
}

run_10nodes() {
    local run_name=$1 exp_type=$2 seed=$3 reqs=$4
    echo ">>> Executando (10 NÓS): $run_name (Seed=$seed)"
    NUM_NODES=10 NODE4_NEXT_HOST=node5 RUN_NAME="$run_name" EXP_TYPE="$exp_type" \
    SYNC_ENABLED=1 NUM_TOKENS=1 BASE_SEED="$seed" VERBOSE_LOGS=0 \
    C0_REQS="$reqs" OTHER_REQS="$reqs" \
    C0_MIN_SLEEP=0 C0_MAX_SLEEP=0 MIN_SLEEP_MS=0 MAX_SLEEP_MS=0 \
    docker compose -f docker-compose.yml -f docker-compose.10nodes.yml \
    up --exit-code-from observer > "logs/${run_name}.log" 2>&1 || true
    docker compose -f docker-compose.yml -f docker-compose.10nodes.yml down --remove-orphans >/dev/null 2>&1
}

# 1. Sem Sincronização (prova detecção de colisões)
run_5nodes "nosync_rep1" "nosync" 0 1 101 10 10 0 0 0 0

# 2. Carga Normal (3 repetições obrigatórias)
for i in 1 2 3; do
    seed=$((100 * i + 1))
    run_5nodes "normal_5_rep${i}" "normal_5" 1 1 "$seed" 10 10 1000 5000 1000 5000
done

# 3. Alta Contenção - 5 nós (3 repetições obrigatórias)
for i in 1 2 3; do
    seed=$((100 * i + 1))
    run_5nodes "contention_5_rep${i}" "contention_5" 1 1 "$seed" 10 10 0 0 0 0
done

# 4. Carga Desigual - 5 nós
run_5nodes "unequal_5_rep1" "unequal_5" 1 1 101 25 10 0 0 1000 5000

# 5. Escalabilidade: Alta Contenção com 10 Nós
run_10nodes "contention_10_rep1" "contention_10" 101 10

# 6. Extensão: Semáforo Distribuído (K=2 e K=3)
run_5nodes "semaphore_k2_rep1" "semaphore_k2" 1 2 101 12 12 0 0 0 0
run_5nodes "semaphore_k3_rep1" "semaphore_k3" 1 3 101 12 12 0 0 0 0

echo ">>> Bateria finalizada! Execute 'make analyze' para auditar e gerar os gráficos."