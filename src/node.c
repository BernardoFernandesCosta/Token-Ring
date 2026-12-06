#include "../include/common.h"
#include "../include/ring_sync.h"
#include "../include/resource_sim.h"
#include <signal.h>

#define MAX_QUEUE 256
#define MAX_METRICS 512

typedef struct {
    int client_sock;
    int client_id;
    int req_seq;
} PendingRequest;

static PendingRequest fifo_queue[MAX_QUEUE];
static int q_head = 0, q_tail = 0, q_count = 0;
static int clients_done = 0;
static int expected_clients = 1;

static pthread_mutex_t queue_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cv_queue_ready = PTHREAD_COND_INITIALIZER;
static pthread_cond_t cv_queue_space = PTHREAD_COND_INITIALIZER;

static void handle_sigterm(int sig) {
    (void)sig;
    ring_stop();
    _exit(0);
}

static int cmp_double(const void *a, const void *b) {
    double da = *(const double*)a;
    double db = *(const double*)b;
    return (da > db) - (da < db);
}

static void enqueue_request(PendingRequest req) {
    pthread_mutex_lock(&queue_lock);
    while (q_count == MAX_QUEUE) {
        pthread_cond_wait(&cv_queue_space, &queue_lock);
    }
    fifo_queue[q_tail] = req;
    q_tail = (q_tail + 1) % MAX_QUEUE;
    q_count++;
    pthread_cond_signal(&cv_queue_ready);
    pthread_mutex_unlock(&queue_lock);
}

static int dequeue_request(PendingRequest *out) {
    pthread_mutex_lock(&queue_lock);
    while (q_count == 0 && clients_done < expected_clients) {
        pthread_cond_wait(&cv_queue_ready, &queue_lock);
    }
    if (q_count == 0) {
        pthread_mutex_unlock(&queue_lock);
        return 0;
    }
    *out = fifo_queue[q_head];
    q_head = (q_head + 1) % MAX_QUEUE;
    q_count--;
    pthread_cond_signal(&cv_queue_space);
    pthread_mutex_unlock(&queue_lock);
    return 1;
}

static void* client_reader_thread(void *arg) {
    int client_sock = *(int*)arg;
    free(arg);

    Message req;
    while (recv(client_sock, &req, sizeof(Message), MSG_WAITALL) == sizeof(Message)) {
        if (req.type == MSG_REQUEST) {
            PendingRequest pr = {
                .client_sock = client_sock,
                .client_id = req.client_id,
                .req_seq = req.req_seq
            };
            enqueue_request(pr);
        }
    }

    close(client_sock);
    pthread_mutex_lock(&queue_lock);
    clients_done++;
    pthread_cond_signal(&cv_queue_ready);
    pthread_mutex_unlock(&queue_lock);
    return NULL;
}

static void* client_acceptor_thread(void *arg) {
    (void)arg;
    int server_fd = create_server_socket(NODE_CLIENT_PORT);

    for (int i = 0; i < expected_clients; i++) {
        int sock = accept(server_fd, NULL, NULL);
        if (sock < 0) continue;

        int *p_sock = malloc(sizeof(int));
        *p_sock = sock;
        pthread_t tid;
        pthread_create(&tid, NULL, client_reader_thread, p_sock);
        pthread_detach(tid);
    }

    close(server_fd);
    return NULL;
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    signal(SIGTERM, handle_sigterm);
    signal(SIGINT, handle_sigterm);

    int node_id = getenv("NODE_ID") ? atoi(getenv("NODE_ID")) : 0;
    const char *next_host = getenv("NEXT_HOST") ? getenv("NEXT_HOST") : "127.0.0.1";
    const char *observer_host = getenv("OBSERVER_HOST") ? getenv("OBSERVER_HOST") : "127.0.0.1";
    int sync_enabled = getenv("SYNC_ENABLED") ? atoi(getenv("SYNC_ENABLED")) : 1;
    int num_tokens = getenv("NUM_TOKENS") ? atoi(getenv("NUM_TOKENS")) : 1;
    int verbose = getenv("VERBOSE_LOGS") ? atoi(getenv("VERBOSE_LOGS")) : 1;
    unsigned int base_seed = getenv("BASE_SEED") ? (unsigned int)atoi(getenv("BASE_SEED")) : 42;
    unsigned int rng_seed = base_seed + (unsigned int)(node_id * 9973);

    ring_init(node_id, next_host, sync_enabled, num_tokens, verbose);

    pthread_t acc_tid;
    pthread_create(&acc_tid, NULL, client_acceptor_thread, NULL);
    pthread_detach(acc_tid);

    double wait_times[MAX_METRICS];
    int completed = 0;

    PendingRequest current;
    while (dequeue_request(&current)) {
        double wait_ms = 0.0;
        int tok_id = 0;
        long tok_seq = 0;

        ring_acquire("R", current.client_id, current.req_seq, &wait_ms, &tok_id, &tok_seq);
        resource_access_sim(node_id, observer_host, current.client_id, current.req_seq,
                            tok_id, tok_seq, &rng_seed, verbose);
        ring_release("R", current.client_id, current.req_seq);

        if (completed < MAX_METRICS) wait_times[completed++] = wait_ms;

        Message resp = {
            .type = MSG_COMMITTED,
            .node_id = node_id,
            .client_id = current.client_id,
            .req_seq = current.req_seq
        };
        send(current.client_sock, &resp, sizeof(Message), 0);

        if (verbose) {
            char ts[32];
            get_wall_clock(ts, sizeof(ts));
            printf("✅ [%s] [NO %d] [6. COMMITTED] Confirmado acesso #%d para Cliente %d\n",
                   ts, node_id, current.req_seq, current.client_id);
        }
    }

    double median_wait = 0.0;
    if (completed > 0) {
        qsort(wait_times, completed, sizeof(double), cmp_double);
        median_wait = (completed % 2 == 1)
            ? wait_times[completed / 2]
            : (wait_times[(completed / 2) - 1] + wait_times[completed / 2]) / 2.0;
    }

    int obs_sock = connect_to_host(observer_host, OBSERVER_PORT, 30);
    if (obs_sock >= 0) {
        Message summary = {
            .type = MSG_NODE_SUMMARY,
            .node_id = node_id,
            .completed_reqs = completed,
            .median_wait_ms = median_wait,
            .token_msgs_sent = ring_get_tokens_sent(),
            .seed_used = rng_seed
        };
        send(obs_sock, &summary, sizeof(Message), 0);
        close(obs_sock);
    }

    while (1) sleep(1);
    return 0;
}