#include "../include/common.h"

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);

    int client_id = getenv("CLIENT_ID") ? atoi(getenv("CLIENT_ID")) : 0;
    const char *target_host = getenv("TARGET_NODE_HOST") ? getenv("TARGET_NODE_HOST") : "127.0.0.1";
    int min_sleep_ms = getenv("MIN_SLEEP_MS") ? atoi(getenv("MIN_SLEEP_MS")) : 1000;
    int max_sleep_ms = getenv("MAX_SLEEP_MS") ? atoi(getenv("MAX_SLEEP_MS")) : 5000;
    int fixed_requests = getenv("NUM_REQUESTS") ? atoi(getenv("NUM_REQUESTS")) : 0;
    int verbose = getenv("VERBOSE_LOGS") ? atoi(getenv("VERBOSE_LOGS")) : 1;
    unsigned int base_seed = getenv("BASE_SEED") ? (unsigned int)atoi(getenv("BASE_SEED")) : 42;
    unsigned int seed = base_seed + (unsigned int)(client_id * 7919);

    int num_requests = (fixed_requests >= 10) ? fixed_requests : (10 + (rand_r(&seed) % 41));

    sleep(3);

    int sock = connect_to_host(target_host, NODE_CLIENT_PORT, 50);
    if (sock < 0) {
        fprintf(stderr, "[CLIENTE %d] Falha ao conectar a %s\n", client_id, target_host);
        return EXIT_FAILURE;
    }

    char ts[32];
    if (verbose) {
        get_wall_clock(ts, sizeof(ts));
        printf("[%s] [CLIENTE %d] Conectado a %s | Pedidos=%d | Pausa=[%d..%dms] | Seed=%u\n",
               ts, client_id, target_host, num_requests, min_sleep_ms, max_sleep_ms, seed);
    }

    for (int seq = 1; seq <= num_requests; seq++) {
        Message req = {
            .type = MSG_REQUEST,
            .node_id = client_id,
            .client_id = client_id,
            .req_seq = seq
        };

        if (send(sock, &req, sizeof(Message), 0) < 0) break;

        Message resp;
        if (recv(sock, &resp, sizeof(Message), MSG_WAITALL) != sizeof(Message)) break;

        if (verbose && resp.type == MSG_COMMITTED) {
            get_wall_clock(ts, sizeof(ts));
            printf("[%s] [CLIENTE %d] COMMITTED C%d-S%d (%d/%d)\n",
                   ts, client_id, client_id, seq, seq, num_requests);
        }

        if (seq < num_requests && max_sleep_ms > 0) {
            int range = max_sleep_ms - min_sleep_ms;
            int pause_ms = min_sleep_ms + (range > 0 ? (rand_r(&seed) % (range + 1)) : 0);
            usleep(pause_ms * 1000);
        }
    }

    close(sock);
    return EXIT_SUCCESS;
}