#ifndef RING_SYNC_H
#define RING_SYNC_H

void ring_init(int node_id, const char *next_host, int sync_enabled, int num_tokens, int verbose_logs);
void ring_acquire(const char *resource, int client_id, int req_seq,
                  double *wait_ms_out, int *token_id_out, long *token_seq_out);
void ring_release(const char *resource, int client_id, int req_seq);
long ring_get_tokens_sent(void);
void ring_stop(void);

#endif