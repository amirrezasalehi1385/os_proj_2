#ifndef LAB_H
#define LAB_H
#include <pthread.h>
#include <stdint.h>
#include <stddef.h>
#include <sys/types.h>
#include <stdatomic.h>
#define MAX_SERVERS 10
#define NS 1000000000LL
#define HIGH_BURST 3
typedef struct { int server; char timestamp[32], service[32], severity[16], message[128]; } Record;
typedef struct {
    Record *items[2]; /* 0 = normal, 1 = high; shared logical capacity */
    size_t capacity, head[2], lane_count[2], count, peak;
    unsigned high_streak;
    uint64_t accepted; int closed;
    pthread_mutex_t lock; pthread_cond_t not_empty, not_full;
} Queue;
typedef struct { int64_t recent[5], last_alert; unsigned count; int has_alert; uint64_t alerts, suppressed; } Rule;
typedef struct { uint64_t total, errors, warns; Rule rules[2]; } Stats;
typedef int64_t (*Clock)(void *);
typedef struct { int server, rule; int64_t time_ns; } Alert;
typedef struct { int fd; pid_t pid; atomic_int failed; } Audit;
typedef struct {
    Stats server[MAX_SERVERS];
    pthread_mutex_t lock[MAX_SERVERS];
    Clock clock; void *clock_arg;
    Audit *audit; /* NULL permits direct output in standalone unit tests */
} Engine;
typedef struct { Queue *queue; Engine *engine; unsigned delay_us; } WorkerArgs;
typedef struct { pid_t pid[MAX_SERVERS]; int n; int failed; } Children;
/* Student API. All init functions return 0 on success; queue push/pop return 1 on success, 0 on closed/drained. */
int queue_init(Queue *, size_t);
int queue_push(Queue *, const Record *);
int queue_pop(Queue *, Record *);
void queue_close(Queue *);
void queue_destroy(Queue *);
int engine_init(Engine *, Clock, void *);
void engine_process(Engine *, const Record *);
void engine_destroy(Engine *);
/* Audit process: start before threads, send after releasing server locks,
 * finish only after all processing workers have joined. */
int audit_start(Audit *);
int audit_send(Audit *, const Alert *);
int audit_finish(Audit *);
void *worker(void *);
int children_spawn(Children *, int n, int port, int records, unsigned delay_us, unsigned seed);
void children_poll(Children *);
void children_stop(Children *);
void children_join(Children *);
int run_project(int n, int workers, size_t capacity, int records, unsigned delay_us, unsigned seed, unsigned work_us);
/* Provided API. */
typedef struct Input Input;
typedef int (*RecordCallback)(void *, const Record *);
Input *input_open(int n, int *port);
int input_start(Input *, RecordCallback, void *);
int input_done(Input *);
int input_failed(Input *);
void stop_input(Input *);
void join_input(Input *);
void input_free(Input *);
int64_t monotonic_ns(void *);
void sleep_us(unsigned);
void print_summary(const Queue *, const Engine *, int interrupted, int failed, double seconds, double cpu_seconds, long rss_kb);
#endif
