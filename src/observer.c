#include "../include/common.h"

#define C_RESET   "\033[0m"
#define C_GREEN   "\033[1;32m"
#define C_YELLOW  "\033[1;33m"
#define C_RED     "\033[1;31m"
#define C_CYAN    "\033[1;36m"

static void print_visual_ring(const int node_in_cs[MAX_NODES], int num_nodes, int active_count, int max_permits) {
    printf("   Anel (%d nos): ", num_nodes);
    for (int i = 0; i < num_nodes; i++) {
        if (node_in_cs[i]) {
            if (active_count > max_permits) {
                printf(C_RED "[COLISAO P%d]" C_RESET, i);
            } else {
                printf(C_GREEN "[P%d EM R]" C_RESET, i);
            }
        } else {
            printf("(P%d)", i);
        }
        printf("->");
    }
    printf("(P0)\n");
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);

    int num_nodes = getenv("NUM_NODES") ? atoi(getenv("NUM_NODES")) : 5;
    int max_permits = getenv("MAX_PERMITS") ? atoi(getenv("MAX_PERMITS")) : 1;
    int sync_enabled = getenv("SYNC_ENABLED") ? atoi(getenv("SYNC_ENABLED")) : 1;
    int base_seed = getenv("BASE_SEED") ? atoi(getenv("BASE_SEED")) : 42;
    const char *run_name = getenv("RUN_NAME") ? getenv("RUN_NAME") : "default_run";
    const char *exp_type = getenv("EXP_TYPE") ? getenv("EXP_TYPE") : "normal";
    const char *results_root = getenv("RESULTS_DIR") ? getenv("RESULTS_DIR") : "/results";

    if (num_nodes > MAX_NODES) num_nodes = MAX_NODES;

    char run_dir[256], events_path[300], summary_path[300], nodes_path[300];
    snprintf(run_dir, sizeof(run_dir), "%s/%s", results_root, run_name);
    mkdir(results_root, 0777);
    mkdir(run_dir, 0777);
    snprintf(events_path, sizeof(events_path), "%s/events.csv", run_dir);
    snprintf(summary_path, sizeof(summary_path), "%s/summary.csv", run_dir);
    snprintf(nodes_path, sizeof(nodes_path), "%s/nodes_summary.csv", run_dir);

    FILE *f_events = fopen(events_path, "w");
    if (f_events) {
        fprintf(f_events, "rel_ms,wall_clock,event,node_id,client_id,req_seq,token_id,token_seq,active_in_cs\n");
    }

    int server_fd = create_server_socket(OBSERVER_PORT);
    int active_in_cs = 0;
    int max_active_observed = 0;
    int node_in_cs[MAX_NODES] = {0};
    int total_violations = 0;
    int total_accesses = 0;
    int accesses_per_node[MAX_NODES] = {0};

    int nodes_finished = 0;
    double node_medians[MAX_NODES] = {0};
    long node_token_msgs[MAX_NODES] = {0};
    int node_completed[MAX_NODES] = {0};
    unsigned int node_seeds[MAX_NODES] = {0};

    double exp_start_ms = 0.0;
    double exp_end_ms = 0.0;

    char ts[32];
    get_wall_clock(ts, sizeof(ts));
    printf(C_CYAN "================================================================================\n");
    printf(" [%s] OBSERVADOR | Run=%s | Nos=%d | Limite K=%d | Sync=%s | Seed=%d\n",
           ts, run_name, num_nodes, max_permits, sync_enabled ? "ON" : "OFF", base_seed);
    printf("================================================================================\n" C_RESET);

    while (nodes_finished < num_nodes) {
        int client_sock = accept(server_fd, NULL, NULL);
        if (client_sock < 0) continue;

        Message msg;
        ssize_t n = recv(client_sock, &msg, sizeof(Message), MSG_WAITALL);
        if (n == sizeof(Message)) {
            get_wall_clock(ts, sizeof(ts));
            double now_ms = get_monotonic_ms();

            if (msg.type == MSG_BEGIN) {
                if (exp_start_ms == 0.0) exp_start_ms = now_ms;
                double rel_ms = now_ms - exp_start_ms;

                active_in_cs++;
                if (active_in_cs > max_active_observed) max_active_observed = active_in_cs;
                if (msg.node_id >= 0 && msg.node_id < num_nodes) node_in_cs[msg.node_id] = 1;

                if (f_events) {
                    fprintf(f_events, "%.3f,%s,BEGIN,%d,%d,%d,%d,%ld,%d\n",
                            rel_ms, ts, msg.node_id, msg.client_id, msg.req_seq,
                            msg.token_id, msg.token_seq, active_in_cs);
                    fflush(f_events);
                }

                if (active_in_cs > max_permits) {
                    total_violations++;
                    printf("\n" C_RED "🚨 [%s] [VIOLACAO!] No %d entrou em R | Ativos=%d > Limite K=%d" C_RESET "\n",
                           ts, msg.node_id, active_in_cs, max_permits);
                    print_visual_ring(node_in_cs, num_nodes, active_in_cs, max_permits);
                } else {
                    printf("\n" C_GREEN "🔒 [%s] [BEGIN] No=%d | Req=C%d-S%d | Token#%d (Seq=%ld) | Ativos=%d/%d" C_RESET "\n",
                           ts, msg.node_id, msg.client_id, msg.req_seq,
                           msg.token_id, msg.token_seq, active_in_cs, max_permits);
                    print_visual_ring(node_in_cs, num_nodes, active_in_cs, max_permits);
                }

                Message ack = { .type = MSG_ACK };
                send(client_sock, &ack, sizeof(Message), 0);

            } else if (msg.type == MSG_END) {
                double rel_ms = now_ms - exp_start_ms;
                active_in_cs--;
                if (msg.node_id >= 0 && msg.node_id < num_nodes) {
                    node_in_cs[msg.node_id] = 0;
                    accesses_per_node[msg.node_id]++;
                }
                total_accesses++;

                if (f_events) {
                    fprintf(f_events, "%.3f,%s,END,%d,%d,%d,%d,%ld,%d\n",
                            rel_ms, ts, msg.node_id, msg.client_id, msg.req_seq,
                            msg.token_id, msg.token_seq, active_in_cs);
                    fflush(f_events);
                }

                printf(C_YELLOW "🔓 [%s] [END]   No=%d | Req=C%d-S%d | Token#%d | Ativos=%d/%d" C_RESET "\n",
                       ts, msg.node_id, msg.client_id, msg.req_seq,
                       msg.token_id, active_in_cs, max_permits);

                Message ack = { .type = MSG_ACK };
                send(client_sock, &ack, sizeof(Message), 0);
                exp_end_ms = now_ms;

            } else if (msg.type == MSG_NODE_SUMMARY) {
                if (msg.node_id >= 0 && msg.node_id < num_nodes) {
                    node_medians[msg.node_id] = msg.median_wait_ms;
                    node_token_msgs[msg.node_id] = msg.token_msgs_sent;
                    node_completed[msg.node_id] = msg.completed_reqs;
                    node_seeds[msg.node_id] = msg.seed_used;
                }
                nodes_finished++;
                printf(C_CYAN "ℹ️  [%s] [STATUS] No %d concluiu (%d/%d nos finalizados)\n" C_RESET,
                       ts, msg.node_id, nodes_finished, num_nodes);
            }
        }
        close(client_sock);
    }

    if (f_events) fclose(f_events);

    long total_token_msgs = 0;
    double sum_medians = 0.0;
    for (int i = 0; i < num_nodes; i++) {
        total_token_msgs += node_token_msgs[i];
        sum_medians += node_medians[i];
    }
    double avg_median_wait = (num_nodes > 0) ? (sum_medians / num_nodes) : 0.0;
    double total_time_s = (exp_end_ms - exp_start_ms) / 1000.0;
    double msgs_per_entry = (total_accesses > 0) ? ((double)total_token_msgs / total_accesses) : 0.0;

    FILE *f_sum = fopen(summary_path, "w");
    if (f_sum) {
        fprintf(f_sum, "run_name,exp_type,num_nodes,max_permits,sync_enabled,base_seed,"
                       "total_accesses,total_violations,max_active_observed,total_time_s,"
                       "avg_median_wait_ms,total_token_msgs,msgs_per_entry,instrumentation_msgs\n");
        fprintf(f_sum, "%s,%s,%d,%d,%d,%d,%d,%d,%d,%.3f,%.3f,%ld,%.3f,%d\n",
                run_name, exp_type, num_nodes, max_permits, sync_enabled, base_seed,
                total_accesses, total_violations, max_active_observed, total_time_s,
                avg_median_wait, total_token_msgs, msgs_per_entry, total_accesses * 2);
        fclose(f_sum);
    }

    FILE *f_nodes = fopen(nodes_path, "w");
    if (f_nodes) {
        fprintf(f_nodes, "node_id,accesses,completed_reported,median_wait_ms,token_msgs_sent,rng_seed\n");
        for (int i = 0; i < num_nodes; i++) {
            fprintf(f_nodes, "%d,%d,%d,%.3f,%ld,%u\n",
                    i, accesses_per_node[i], node_completed[i],
                    node_medians[i], node_token_msgs[i], node_seeds[i]);
        }
        fclose(f_nodes);
    }

    printf("\n" C_CYAN "╔══════════════════════════════════════════════════════════════════════════════╗\n");
    printf("║                 RELATÓRIO FINAL DO VERIFICADOR (%-18s)         ║\n", run_name);
    printf("╠══════════════════════════════════════════════════════════════════════════════╣\n" C_RESET);
    if (total_violations == 0) {
        printf("║ Propriedade (Ativos <= %d) : " C_GREEN "✅ APROVADO (0 violações | Pico simultâneo=%d/%d)" C_RESET " ║\n",
               max_permits, max_active_observed, max_permits);
    } else {
        printf("║ Propriedade (Ativos <= %d) : " C_RED "❌ REPROVADO (%3d violações | Pico=%d/%d)" C_RESET "       ║\n",
               max_permits, total_violations, max_active_observed, max_permits);
    }
    printf("║ Pedidos Concluídos        : %-48d ║\n", total_accesses);
    printf("║ Tempo Total / Espera Med. : %-6.2fs | Espera Mediana Média: %-8.2f ms      ║\n", total_time_s, avg_median_wait);
    printf("║ Custo de Mensagens        : %-7ld tokens (%.2f/entrada) | %d instr.        ║\n",
           total_token_msgs, msgs_per_entry, total_accesses * 2);
    printf(C_CYAN "╠══════════╦═════════════════╦═══════════════════════╦═════════════════════════╣\n");
    printf("║ Nó / Par ║ Acessos Feitos  ║ Espera Mediana (ms)   ║ Tokens Repassados       ║\n");
    printf("╠══════════╬═════════════════╬═══════════════════════╬═════════════════════════╣\n" C_RESET);
    for (int i = 0; i < num_nodes; i++) {
        printf("║ P%-2d (C%-2d)║ %7d acessos ║ %14.2f ms     ║ %15ld msgs    ║\n",
               i, i, accesses_per_node[i], node_medians[i], node_token_msgs[i]);
    }
    printf(C_CYAN "╚══════════╩═════════════════╩═══════════════════════╩═════════════════════════╝\n" C_RESET);

    close(server_fd);
    return (total_violations == 0) ? EXIT_SUCCESS : EXIT_FAILURE;
}