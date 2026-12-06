#include "../include/common.h"
#include "../include/resource_sim.h"

static void notify_observer(const char *observer_host, MsgType type,
                            int node_id, int client_id, int req_seq,
                            int token_id, long token_seq) {
    int sock = connect_to_host(observer_host, OBSERVER_PORT, 30);
    if (sock < 0) return;

    Message msg = {
        .type = type,
        .node_id = node_id,
        .client_id = client_id,
        .req_seq = req_seq,
        .token_id = token_id,
        .token_seq = token_seq
    };
    send(sock, &msg, sizeof(Message), 0);

    Message ack;
    recv(sock, &ack, sizeof(Message), MSG_WAITALL);
    close(sock);
}

void resource_access_sim(int node_id, const char *observer_host,
                         int client_id, int req_seq,
                         int token_id, long token_seq,
                         unsigned int *rng_seed, int verbose_logs) {
    char ts[32];
    int sleep_ms = 200 + (rand_r(rng_seed) % 801); // 200ms a 1000ms

    if (verbose_logs) {
        get_wall_clock(ts, sizeof(ts));
        printf("⏳ [%s] [NO %d] [3. ENTER]   Escrevendo em R por %d ms (Req C%d-S%d | Token#%d)\n",
               ts, node_id, sleep_ms, client_id, req_seq, token_id);
    }

    notify_observer(observer_host, MSG_BEGIN, node_id, client_id, req_seq, token_id, token_seq);
    usleep(sleep_ms * 1000);
    notify_observer(observer_host, MSG_END, node_id, client_id, req_seq, token_id, token_seq);

    if (verbose_logs) {
        get_wall_clock(ts, sizeof(ts));
        printf("🏁 [%s] [NO %d] [4. EXIT]    Concluiu escrita de %d ms em R (Req C%d-S%d)\n",
               ts, node_id, sleep_ms, client_id, req_seq);
    }
}