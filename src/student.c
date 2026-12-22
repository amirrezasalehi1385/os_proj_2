#define _POSIX_C_SOURCE 200809L
#include "lab.h"
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <math.h>
int queue_init(Queue *q, size_t capacity) {
  /* STUDENT_BEGIN queue_init */
  memset(q, 0, sizeof *q);
  q->capacity =capacity;
  if(pthread_mutex_init(&q->lock, NULL) != 0){
    return -1;
  }
  if (pthread_cond_init(&q->not_empty, NULL) != 0)
  {
    pthread_mutex_destroy(&q->lock);
    return -1;
  }
  if ( pthread_cond_init(&q->not_full, NULL) != 0)
  {     
    pthread_mutex_destroy(&q->lock);
    pthread_cond_destroy(&q->not_empty);
    return -1;
  }
  
  if((q->items[0] = malloc(sizeof(Record) * capacity)) == NULL){
    pthread_mutex_destroy(&q->lock);
    pthread_cond_destroy(&q->not_empty);
    pthread_cond_destroy(&q->not_full);
    return -1;
  }
  if ((q->items[1] = malloc(sizeof(Record) * capacity)) == NULL)
  {
    pthread_mutex_destroy(&q->lock);
    pthread_cond_destroy(&q->not_empty);
    pthread_cond_destroy(&q->not_full);
    free(q->items[0]);
    return -1;
  }
  return 0;
  
  /* STUDENT_END queue_init */
}
int queue_push(Queue *q, const Record *r) {
  /* STUDENT_BEGIN queue_push */
  int i = (strcmp(r->severity, "ERROR") == 0 || strcmp(r->severity, "WARN") == 0) ? 1: 0;
  pthread_mutex_lock(&q->lock);
  while (q->count == q->capacity && !q->closed)
  {
    pthread_cond_wait(&q->not_full, &q->lock);
  }
  if(q->closed){
    pthread_mutex_unlock(&q->lock);
    return 0;
  }
  size_t idx = (q->head[i] + q->lane_count[i]) % q->capacity;
  q->items[i][idx] = *r;
  q->count++;
  q->lane_count[i]++;
  q->accepted++;
  if(q->count > q->peak){
    q->peak = q->count;
  }
  pthread_cond_signal(&q->not_empty);
  pthread_mutex_unlock(&q->lock);
  return 1;  
  /* STUDENT_END queue_push */
}
int queue_pop(Queue *q, Record *r) {
  /* STUDENT_BEGIN queue_pop */
  pthread_mutex_lock(&q->lock);
  while (q->count == 0 && !q->closed)
  {
    pthread_cond_wait(&q->not_empty, &q->lock);
  }
  if(q->closed && q->count==0){
    pthread_mutex_unlock(&q->lock);
    return 0;
  }
  int i;
  if(q->lane_count[0] == 0){
    i = 1;
    q->high_streak = 0;
  }else if(q->lane_count[1] == 0){
    i = 0;
    q->high_streak = 0;
  }else if (q->high_streak < 3){
      i = 1;
      q->high_streak++;
  }else {
      i = 0;
      q->high_streak = 0;
  }
  size_t idx = q->head[i];
  *r = q->items[i][idx];
  q->head[i] = (idx + 1) % (q->capacity);
  q->count--;
  q->lane_count[i]--;

  pthread_cond_signal(&q->not_full);
  pthread_mutex_unlock(&q->lock);
  return 1;  
  /* STUDENT_END queue_pop */
}
void queue_close(Queue *q) {
    pthread_mutex_lock(&q->lock);

    q->closed = 1;

    pthread_cond_broadcast(&q->not_empty);
    pthread_cond_broadcast(&q->not_full);

    pthread_mutex_unlock(&q->lock);
}
void queue_destroy(Queue *q) {
  /* STUDENT_BEGIN queue_destroy */
  free(q->items[0]);
  free(q->items[1]);
  pthread_mutex_destroy(&q->lock);
  pthread_cond_destroy(&q->not_empty);
  pthread_cond_destroy(&q->not_full);

  /* STUDENT_END queue_destroy */
}
int engine_init(Engine *e, Clock clock, void *arg) {
  /* STUDENT_BEGIN engine_init */
  memset(e, 0, sizeof * e);
  e->clock = clock ? clock: monotonic_ns;
  e->clock_arg = arg;
  for (int i = 0; i < MAX_SERVERS; i++)
  {
    if(pthread_mutex_init(&e->lock[i], NULL) != 0){
      for (int j = 0; j < i; j++)
      {
        pthread_mutex_destroy(&e->lock[j]);
      }
      return -1;
    }
  }
  
  return 0;
  /* STUDENT_END engine_init */
}
/* Caller holds the corresponding server lock. */
static int rule_update(Rule *r, unsigned k, int64_t t) {
    if (r->count < k) {
        r->recent[r->count] = t;
        r->count++;
    }else if (r->count == k) {
        for (unsigned i = 0; i < k - 1; i++) {
            r->recent[i] = r->recent[i + 1];
        }
        r->recent[k - 1] = t;
    }
    if (r->count < k)
    {
      return 0;
    }
    
    if (r->recent[k - 1] - r->recent[0] < 10 * NS) {
            if (r->has_alert == 0 || t - r->last_alert >= 60 * NS) {
                r->alerts++;
                r->last_alert = t;
                r->has_alert = 1;
                return 1;
            }
            else {
                r->suppressed++;
                return 0;
            }
      }
      return 0;
}
void engine_process(Engine *e, const Record *r) {
  /* STUDENT_BEGIN engine_process */
  if (r->server > MAX_SERVERS || r->server < 1)
  {
    return;
  }
  
  int server = r->server - 1;
  Stats *stats = &e->server[server];
  int notif = 0;
  pthread_mutex_lock(&e->lock[server]);
  int64_t t = e->clock(e->clock_arg);
  stats->total++;
  Alert alert;
  alert.server = r->server;
  alert.time_ns = t;
  if (strcmp(r->severity, "ERROR") == 0){
    if (rule_update(&stats->rules[0], 5, t) == 1)
    {
      notif = 1;
      alert.rule = 0;
    }
    stats->errors++;
  }
  if (strcmp(r->severity, "WARN") == 0) {
    stats->warns++;
  }
  if (strcmp(r->severity , "WARN") == 0 && strcmp(r->service, "auth")==0 && strcmp(r->message, "Login failed") == 0){
    if (rule_update(&stats->rules[1], 3, t) == 1)
    {
      notif = 1;
      alert.rule = 1;
    }
  }
  pthread_mutex_unlock(&e->lock[server]);  

  if (notif)
  {
    if (e->audit != NULL)
    {
      audit_send(e->audit, &alert);
    }else {
      const char *name = alert.rule == 0 ? "ERROR" : "LOGIN";
      printf("ALERT\tserver=%d\trule=%s\ttime_ns=%lld\n", r->server, name, (long long)alert.time_ns);
    }
    
  }
  
  /* STUDENT_END engine_process */
}
void engine_destroy(Engine *e) {
  /* STUDENT_BEGIN engine_destroy */
  for (int i = 0; i < MAX_SERVERS; i++)
  {
    pthread_mutex_destroy(&e->lock[i]);
  }
  /* STUDENT_END engine_destroy */
}
/* Fixed-size events are small enough for an atomic blocking pipe write.
 * The reader must still tolerate arbitrary short reads and EINTR. */
_Static_assert(sizeof(Alert) <= PIPE_BUF, "Alert must fit in PIPE_BUF");
static int audit_read_loop(int fd) {
    /* STUDENT_BEGIN audit_read_loop */

    Alert msg;
    size_t got = 0;

    for (;;) {
        ssize_t n = read(fd, (char *)&msg + got, sizeof(msg) - got);

        if (n > 0) {
            got += n;

            if (got == sizeof(msg)) {

                if (msg.server < 1 || msg.server > MAX_SERVERS ||
                    (msg.rule != 0 && msg.rule != 1)) {
                    return 1;
                }

                const char *name = msg.rule == 0 ? "ERROR" : "LOGIN";

                if (printf("ALERT server=%d rule=%s time_ns=%lld\n",
                           msg.server, name, (long long)msg.time_ns) < 0) {
                    return 1;
                }

                if (fflush(stdout) == EOF) {
                    return 1;
                }

                got = 0;
            }
        }
        else if (n == 0) {
            return got == 0 ? 0 : 1;
        }
        else {
            if (errno == EINTR) {
                continue;
            }

            return 1;
        }
    }

    /* STUDENT_END audit_read_loop */
}
int audit_start(Audit *a) {
    /* STUDENT_BEGIN audit_start */

    int fd[2];

    if (pipe(fd) == -1) {
        return -1;
    }

    if (fcntl(fd[0], F_SETFD, FD_CLOEXEC) == -1 ||
        fcntl(fd[1], F_SETFD, FD_CLOEXEC) == -1) {
        close(fd[0]);
        close(fd[1]);
        return -1;
    }

    pid_t pid = fork();

    if (pid < 0) {
        close(fd[0]);
        close(fd[1]);
        return -1;
    }

    if (pid == 0) {
        sigset_t set;
        sigemptyset(&set);
        sigaddset(&set, SIGINT);
        sigaddset(&set, SIGTERM);

        if (sigprocmask(SIG_BLOCK, &set, NULL) == -1) {
            _exit(1);
        }

        close(fd[1]);

        int result = audit_read_loop(fd[0]);

        close(fd[0]);

        _exit(result == 0 ? 0 : 1);
    }

    close(fd[0]);

    a->fd = fd[1];
    a->pid = pid;
    atomic_store(&a->failed, 0);

    return 0;

    /* STUDENT_END audit_start */
}
int audit_send(Audit *a, const Alert *event) {
    /* STUDENT_BEGIN audit_send */

    ssize_t n;

    do {
        n = write(a->fd, event, sizeof(*event));
    } while (n == -1 && errno == EINTR);

    if (n != sizeof(*event)) {
        atomic_store(&a->failed, 1);
        return -1;
    }

    return 0;

    /* STUDENT_END audit_send */
}
int audit_finish(Audit *a) {
    /* STUDENT_BEGIN audit_finish */

    close(a->fd);
    a->fd = -1;

    int status;
    pid_t w;

    do {
        w = waitpid(a->pid, &status, 0);
    } while (w == -1 && errno == EINTR);

    if (w == -1) {
        return -1;
    }

    a->pid = 0;

    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        return -1;
    }

    if (atomic_load(&a->failed) != 0) {
        return -1;
    }

    return 0;

    /* STUDENT_END audit_finish */
}
void *worker(void *p) {
  /* STUDENT_BEGIN worker */
  WorkerArgs *w = (WorkerArgs *)p;
  Record r;
  while (queue_pop(w->queue, &r))
  {
    if (w->delay_us)
    {
      sleep_us(w->delay_us);
    }
    engine_process(w->engine, &r);
  }
  return NULL;
  
  /* STUDENT_END worker */
}
int children_spawn(Children *c, int n, int port, int records, unsigned delay,
                   unsigned seed) {
  /* STUDENT_BEGIN children_spawn */
  memset(c, 0, sizeof * c);
  for (int i = 1; i <= n; i++) {
    pid_t p = fork();
    if (p < 0) {
      return -1;
    }
    if (p == 0) {
      char buf[5][32];
      snprintf(buf[0], sizeof buf[0], "%d", port);
      snprintf(buf[1], sizeof buf[1], "%d", i);
      snprintf(buf[2], sizeof buf[2], "%d", records);
      snprintf(buf[3], sizeof buf[3], "%u", delay);
      snprintf(buf[4], sizeof buf[4], "%u", seed);
      sigset_t s;
      sigemptyset(&s);
      sigaddset(&s, SIGINT);
      sigaddset(&s, SIGTERM);
      sigprocmask(SIG_UNBLOCK, &s, NULL);  
      execl("./bin/loggen", "loggen", buf[0], buf[1], buf[2], buf[3], buf[4], NULL);
      _exit(1);                             
    }
    c->pid[i - 1] = p;
    c->n++;
  }
  return 0;
  /* STUDENT_END children_spawn */
}
void children_poll(Children *c) {
    /* STUDENT_BEGIN children_poll */

    for (int i = 0; i < c->n; i++) {
        pid_t pid = c->pid[i];

        if (pid == 0) {
            continue;
        }

        int status;
        pid_t w = waitpid(pid, &status, WNOHANG);

        if (w == 0) {
            continue;
        }
        else if (w > 0) {

            /* Child has terminated */
            c->pid[i] = 0;

            if (WIFEXITED(status)) {
                if (WEXITSTATUS(status) != 0) {
                    c->failed = 1;
                }
            }
            else if (WIFSIGNALED(status)) {
                if (WTERMSIG(status) != SIGTERM) {
                    c->failed = 1;
                }
            }
        }
        else {
            if (errno != EINTR) {
                c->failed = 1;
                c->pid[i] = 0;
            }
        }
    }

    /* STUDENT_END children_poll */
}
  
  /* STUDENT_END children_poll */
void children_stop(Children *c) {
  /* STUDENT_BEGIN children_stop */
  for (int i = 0; i < c->n; i++)
  {
    pid_t pid = c->pid[i];
    if (pid == 0)
    {
      continue;
    }
    kill(c->pid[i], SIGTERM);
  }
  
  /* STUDENT_END children_stop */
}
void children_join(Children *c) {
    /* STUDENT_BEGIN children_join */

    for (int i = 0; i < c->n; i++) {
        pid_t pid = c->pid[i];

        if (pid == 0) {
            continue;
        }

        int status;
        pid_t w;

        do {
            w = waitpid(pid, &status, 0);
        } while (w == -1 && errno == EINTR);

        c->pid[i] = 0;

        if (w == -1) {
            c->failed = 1;
            continue;
        }

        if (WIFEXITED(status)) {
            if (WEXITSTATUS(status) != 0) {
                c->failed = 1;
            }
        }
        else if (WIFSIGNALED(status)) {
            if (WTERMSIG(status) != SIGTERM) {
                c->failed = 1;
            }
        }
    }

    /* STUDENT_END children_join */
}
/* Provided callback adapter; queue_push copies the temporary input record. */
static int on_record(void *p, const Record *r) {
    return queue_push((Queue *)p, r);
}
int run_project(int n, int workers, size_t capacity, int records,
                unsigned delay, unsigned seed, unsigned work_us) {
    /* STUDENT_BEGIN run_project */

    Queue q;
    Engine e;
    Audit au;
    Children ch;

    memset(&au, 0, sizeof au);
    memset(&ch, 0, sizeof ch);

    int port = -1;
    Input *in = NULL;

    pthread_t th[64];
    WorkerArgs wa[64];

    int nw = 0;
    int interrupted = 0;
    int failed = 0;

    int q_init_ok = 0;
    int e_init_ok = 0;
    int au_start_ok = 0;
    int in_ok = 0;
    int input_started = 0;

    int64_t t0 = monotonic_ns(NULL);

    if (n < 1 || n > MAX_SERVERS ||
        workers < 1 || workers > 64 ||
        capacity == 0) {
        return 1;
    }

    sigset_t set;
    sigemptyset(&set);
    sigaddset(&set, SIGINT);
    sigaddset(&set, SIGTERM);

    if (pthread_sigmask(SIG_BLOCK, &set, NULL) != 0) {
        return 1;
    }

    signal(SIGPIPE, SIG_IGN);

    /* Initialize queue */
    if (queue_init(&q, capacity) != 0) {
        failed = 1;
    } else {
        q_init_ok = 1;
    }

    /* Initialize engine */
    if (!failed) {
        if (engine_init(&e, NULL, NULL) != 0) {
            failed = 1;
        } else {
            e_init_ok = 1;
        }
    }

    /* Start audit process */
    if (!failed) {
        if (audit_start(&au) != 0) {
            failed = 1;
        } else {
            e.audit = &au;
            au_start_ok = 1;
        }
    }

    /* Open input */
    if (!failed) {
        in = input_open(n, &port);

        if (in == NULL) {
            failed = 1;
        } else {
            in_ok = 1;
        }
    }

    /* Spawn producer processes */
    if (!failed) {
        if (children_spawn(&ch, n, port, records, delay, seed) != 0) {
            failed = 1;
        }
    }

    /* Create worker threads */
    if (!failed) {
        for (int i = 0; i < workers; i++) {

            wa[i].engine = &e;
            wa[i].queue = &q;
            wa[i].delay_us = work_us;

            int rc = pthread_create(&th[i], NULL, worker, &wa[i]);

            if (rc != 0) {
                failed = 1;
                break;
            }

            nw++;
        }
    }

    /* Start input thread */
    if (!failed) {
        if (input_start(in, on_record, &q) != 0) {
            failed = 1;
        } else {
            input_started = 1;
        }
    }

    /* Monitor processes and input */
    if (!failed) {

        fprintf(stderr, "READY\n");

        struct timespec timeout;
        timeout.tv_sec = 0;
        timeout.tv_nsec = 100000000;

        siginfo_t si;

        while (!failed && !interrupted) {

            int sig = sigtimedwait(&set, &si, &timeout);

            if (sig == SIGINT || sig == SIGTERM) {
                interrupted = 1;
                break;
            }

            /* Check input errors */
            if (input_failed(in)) {
                failed = 1;
                break;
            }

            /* Check audit errors */
            if (atomic_load(&au.failed)) {
                failed = 1;
                break;
            }

            /* Check producer processes */
            children_poll(&ch);

            if (ch.failed) {
                failed = 1;
                break;
            }

            /* Check whether all children have exited */
            int all_children_done = 1;

            for (int i = 0; i < ch.n; i++) {
                if (ch.pid[i] != 0) {
                    all_children_done = 0;
                    break;
                }
            }

            /* Normal completion */
            if (input_done(in) && all_children_done) {
                break;
            }
        }
    }

    /* Stop processes on interruption or failure */
    if (interrupted || failed) {

        children_stop(&ch);

        if (in_ok) {
            stop_input(in);
        }
    }

    /* Join input thread */
    if (input_started) {
        join_input(in);
    }

    /* Close queue */
    if (q_init_ok) {
        queue_close(&q);
    }

    /* Join workers */
    for (int i = 0; i < nw; i++) {
        pthread_join(th[i], NULL);
    }

    /* Join producer processes */
    children_join(&ch);

    if (ch.failed) {
        failed = 1;
    }

    /* Finish audit process */
    if (au_start_ok) {
        if (audit_finish(&au) != 0) {
            failed = 1;
        }
    }

    /* Measure execution time */
    double seconds =
        (double)(monotonic_ns(NULL) - t0) / 1e9;

    /* Measure CPU usage and memory */
    struct rusage ru;
    memset(&ru, 0, sizeof ru);

    double cpu = 0.0;
    long rss = 0;

    if (getrusage(RUSAGE_SELF, &ru) == 0) {

        cpu =
            (double)ru.ru_utime.tv_sec +
            (double)ru.ru_utime.tv_usec / 1e6 +
            (double)ru.ru_stime.tv_sec +
            (double)ru.ru_stime.tv_usec / 1e6;

        rss = ru.ru_maxrss;

    } else {
        failed = 1;
    }

    /* Print summary before destroying resources */
    if (q_init_ok && e_init_ok) {
        print_summary(&q, &e, interrupted, failed,
                      seconds, cpu, rss);
    }

    /* Free resources */
    if (in_ok) {
        input_free(in);
    }

    if (e_init_ok) {
        engine_destroy(&e);
    }

    if (q_init_ok) {
        queue_destroy(&q);
    }

    return failed ? 1 : 0;

    /* STUDENT_END run_project */
}