#ifndef RESOURCE_SIM_H
#define RESOURCE_SIM_H

void resource_access_sim(int node_id, const char *observer_host,
                         int client_id, int req_seq,
                         int token_id, long token_seq,
                         unsigned int *rng_seed, int verbose_logs);

#endif