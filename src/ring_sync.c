#include "../include/common.h"
#include "../include/ring_sync.h"

#define C_RESET   "\033[0m"
#define C_BLUE    "\033[1;34m"
#define C_MAGENTA "\033[1;35m"
#define C_CYAN    "\033[1;36m"

static int g_node_id = 0;
static char g_next_host[64] = {0};
static int g_sync_enabled = 1;
static int g_num_tokens = 1;
static int g_verbose = 1;
static volatile int g_running = 1;

static pthread_mutex_t ring_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cv_token_arrived = PTHREAD_COND_INITIALIZER;

static int waiting_for_token = 0;
static int has_token = 0;
static int held_token_id = 0;
static long held_token_seq = 0;
static long token_msgs_sent = 0;

static void forward_token_to_next(int token_id, long next_seq) {
    int sock = connect_to_host(g_next_host, NODE_RING_PORT, 30);
    if (sock >= 0) {
        Message tok = {
            .type = MSG_TOKEN,
            .node_id = g_node_id,
            .token_id = token_id,
            .token_seq = next_seq
        };
        send(sock, &tok, sizeof(Message), 0);
        close(sock);

        pthread_mutex_lock(&ring_lock);
        token_msgs_sent++;
        pthread_mutex_unlock(&ring_lock);
    }
}

static void* ring_listener_thread(void *arg) {
    (void)arg;
    int ring_fd = create_server_socket(NODE_RING_PORT);

    // Nó 0 injeta exatamente K tokens (K=1 para Mutex; K=2 ou 3 para Semáforo)
    if (g_node_id == 0 && g_sync_enabled) {
        sleep(2);
        char ts[32];
        get_wall_clock(ts, sizeof(ts));
        printf(C_MAGENTA "🚀 [%s] [NO 0] Injetando %d token(s) no anel -> %s\n" C_RESET,
               ts, g_num_tokens, g_next_host);

        for (int k = 1; k <= g_num_tokens; k++) {
            forward_token_to_next(k, 1);
            if (k < g_num_tokens) usleep(30000);
        }
    }

    while (g_running) {
        int prev_sock = accept(ring_fd, NULL, NULL);
        if (prev_sock < 0) continue;

        Message msg;
        ssize_t n = recv(prev_sock, &msg, sizeof(Message), MSG_WAITALL);
        close(prev_sock);

        if (n == sizeof(Message) && msg.type == MSG_TOKEN) {
            pthread_mutex_lock(&ring_lock);
            int already_holding = has_token;

            if (waiting_for_token && !has_token) {
                has_token = 1;
                waiting_for_token = 0;
                held_token_id = msg.token_id;
                held_token_seq = msg.token_seq;
                pthread_cond_signal(&cv_token_arrived);
                pthread_mutex_unlock(&ring_lock);
            } else {
                pthread_mutex_unlock(&ring_lock);
                if (!already_holding) usleep(10000);
                if (g_running) {
                    forward_token_to_next(msg.token_id, msg.token_seq + 1);
                }
            }
        }
    }

    close(ring_fd);
    return NULL;
}

void ring_init(int node_id, const char *next_host, int sync_enabled, int num_tokens, int verbose_logs) {
    g_node_id = node_id;
    snprintf(g_next_host, sizeof(g_next_host), "%s", next_host);
    g_sync_enabled = sync_enabled;
    g_num_tokens = (num_tokens >= 1) ? num_tokens : 1;
    g_verbose = verbose_logs;

    pthread_t tid;
    pthread_create(&tid, NULL, ring_listener_thread, NULL);
    pthread_detach(tid);
}

void ring_acquire(const char *resource, int client_id, int req_seq,
                  double *wait_ms_out, int *token_id_out, long *token_seq_out) {
    char ts[32];
    if (g_verbose) {
        get_wall_clock(ts, sizeof(ts));
        printf(C_BLUE "📩 [%s] [NO %d] [1. REQUEST] Pedido C%d-S%d para %s -> Aguardando Token...\n" C_RESET,
               ts, g_node_id, client_id, req_seq, resource);
    }

    double t_start = get_monotonic_ms();
    int tid = 0;
    long tseq = 0;

    if (g_sync_enabled) {
        pthread_mutex_lock(&ring_lock);
        waiting_for_token = 1;
        while (!has_token) {
            pthread_cond_wait(&cv_token_arrived, &ring_lock);
        }
        tid = held_token_id;
        tseq = held_token_seq;
        pthread_mutex_unlock(&ring_lock);
    }

    *wait_ms_out = get_monotonic_ms() - t_start;
    *token_id_out = tid;
    *token_seq_out = tseq;

    if (g_verbose) {
        get_wall_clock(ts, sizeof(ts));
        printf(C_MAGENTA "🔑 [%s] [NO %d] [2. ACQUIRE] Obteve Token#%d (Seq=%ld) p/ %s | Req=C%d-S%d | Espera=%.2fms\n" C_RESET,
               ts, g_node_id, tid, tseq, resource, client_id, req_seq, *wait_ms_out);
    }
}

void ring_release(const char *resource, int client_id, int req_seq) {
    char ts[32];
    int tid_to_send = 0;
    long next_seq = 0;

    if (g_sync_enabled) {
        pthread_mutex_lock(&ring_lock);
        tid_to_send = held_token_id;
        next_seq = held_token_seq + 1;
        has_token = 0;
        held_token_id = 0;
        pthread_mutex_unlock(&ring_lock);
    }

    if (g_verbose) {
        get_wall_clock(ts, sizeof(ts));
        printf(C_CYAN "➡️  [%s] [NO %d] [5. RELEASE] Liberou %s (Req C%d-S%d) -> Passando Token#%d p/ %s\n" C_RESET,
               ts, g_node_id, resource, client_id, req_seq, tid_to_send, g_next_host);
    }

    if (g_sync_enabled) {
        forward_token_to_next(tid_to_send, next_seq);
    }
}

long ring_get_tokens_sent(void) {
    pthread_mutex_lock(&ring_lock);
    long sent = token_msgs_sent;
    pthread_mutex_unlock(&ring_lock);
    return sent;
}

void ring_stop(void) {
    g_running = 0;
}