.PHONY: build demo-mutex demo-nosync demo-sem2 demo-sem3 demo-10nodes run-all verify analyze stop clean

build:
	mkdir -p logs results/charts
	docker compose build

demo-mutex: build
	NUM_NODES=5 NODE4_NEXT_HOST=node0 RUN_NAME=demo_mutex EXP_TYPE=contention_5 \
	SYNC_ENABLED=1 NUM_TOKENS=1 BASE_SEED=101 VERBOSE_LOGS=0 \
	C0_REQS=10 OTHER_REQS=10 C0_MIN_SLEEP=0 C0_MAX_SLEEP=0 MIN_SLEEP_MS=0 MAX_SLEEP_MS=0 \
	docker compose up --exit-code-from observer
	docker compose down --remove-orphans

demo-nosync: build
	NUM_NODES=5 NODE4_NEXT_HOST=node0 RUN_NAME=demo_nosync EXP_TYPE=nosync \
	SYNC_ENABLED=0 NUM_TOKENS=1 BASE_SEED=101 VERBOSE_LOGS=0 \
	C0_REQS=10 OTHER_REQS=10 C0_MIN_SLEEP=0 C0_MAX_SLEEP=0 MIN_SLEEP_MS=0 MAX_SLEEP_MS=0 \
	docker compose up --exit-code-from observer || true
	docker compose down --remove-orphans

demo-sem2: build
	NUM_NODES=5 NODE4_NEXT_HOST=node0 RUN_NAME=demo_sem2 EXP_TYPE=semaphore_k2 \
	SYNC_ENABLED=1 NUM_TOKENS=2 BASE_SEED=101 VERBOSE_LOGS=0 \
	C0_REQS=12 OTHER_REQS=12 C0_MIN_SLEEP=0 C0_MAX_SLEEP=0 MIN_SLEEP_MS=0 MAX_SLEEP_MS=0 \
	docker compose up --exit-code-from observer
	docker compose down --remove-orphans

demo-sem3: build
	NUM_NODES=5 NODE4_NEXT_HOST=node0 RUN_NAME=demo_sem3 EXP_TYPE=semaphore_k3 \
	SYNC_ENABLED=1 NUM_TOKENS=3 BASE_SEED=101 VERBOSE_LOGS=0 \
	C0_REQS=12 OTHER_REQS=12 C0_MIN_SLEEP=0 C0_MAX_SLEEP=0 MIN_SLEEP_MS=0 MAX_SLEEP_MS=0 \
	docker compose up --exit-code-from observer
	docker compose down --remove-orphans

demo-10nodes: build
	NUM_NODES=10 NODE4_NEXT_HOST=node5 RUN_NAME=demo_10nodes EXP_TYPE=contention_10 \
	SYNC_ENABLED=1 NUM_TOKENS=1 BASE_SEED=101 VERBOSE_LOGS=0 \
	C0_REQS=10 OTHER_REQS=10 C0_MIN_SLEEP=0 C0_MAX_SLEEP=0 MIN_SLEEP_MS=0 MAX_SLEEP_MS=0 \
	docker compose -f docker-compose.yml -f docker-compose.10nodes.yml up --exit-code-from observer
	docker compose -f docker-compose.yml -f docker-compose.10nodes.yml down --remove-orphans

run-all:
	./scripts/run_all.sh

verify:
	python3 scripts/verify_logs.py

analyze: verify
	.venv/bin/python scripts/analyze_results.py

stop:
	docker compose -f docker-compose.yml -f docker-compose.10nodes.yml down --remove-orphans

clean: stop
	rm -rf logs/* results/*