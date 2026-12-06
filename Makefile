CC      ?= cc
CFLAGS  ?= -O2 -g
CFLAGS  += -std=c11 -D_GNU_SOURCE -pthread -Wall -Wextra -Wpedantic -Wshadow -Werror
LDFLAGS += -pthread

SRC := src/main.c src/conn.c src/http.c src/queue.c src/evconn.c \
       src/model_blocking.c src/model_thread.c src/model_pool.c \
       src/model_poll.c src/model_epoll.c
HDR := $(wildcard src/*.h)

# Concurrency models exercised by the integration tests.
MODELS := blocking thread pool poll epoll epoll-et

epoll-http: $(SRC) $(HDR)
	$(CC) $(CFLAGS) -o $@ $(SRC) $(LDFLAGS)

tests/test_http: tests/test_http.c src/http.c src/http.h
	$(CC) $(CFLAGS) -o $@ tests/test_http.c src/http.c $(LDFLAGS)

tests/test_queue: tests/test_queue.c src/queue.c src/queue.h
	$(CC) $(CFLAGS) -o $@ tests/test_queue.c src/queue.c $(LDFLAGS)

tests/test_evconn: tests/test_evconn.c src/evconn.c src/conn.c src/http.c $(HDR)
	$(CC) $(CFLAGS) -o $@ tests/test_evconn.c src/evconn.c src/conn.c src/http.c $(LDFLAGS)

test: epoll-http tests/test_http tests/test_queue tests/test_evconn
	./tests/test_http
	./tests/test_queue
	./tests/test_evconn
	for m in $(MODELS); do MODEL=$$m timeout 120 ./tests/integration.sh ./epoll-http || exit 1; done

# Build and test with AddressSanitizer and UndefinedBehaviorSanitizer.
sanitize: clean
	$(MAKE) test CFLAGS="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer" \
	             LDFLAGS="-fsanitize=address,undefined"

# Build and test with ThreadSanitizer, which reports data races between threads.
# (It cannot be combined with AddressSanitizer, hence a separate target.)
tsan: clean
	$(MAKE) test CFLAGS="-O1 -g -fsanitize=thread" LDFLAGS="-fsanitize=thread"

clean:
	rm -f epoll-http tests/test_http tests/test_queue tests/test_evconn

.PHONY: clean test sanitize tsan
