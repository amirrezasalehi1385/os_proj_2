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
/* Implement all marked TODO regions. Provided functions and signatures are
 * fixed. */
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
  /* TODO: implement engine_init. See lab.h and README.md. */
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
  
  return 1;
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
  /* TODO: implement engine_process. See lab.h and README.md. */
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
      if (alert.rule == 0)
      {
        printf("ALERT server=%d rule=ERROR time_ns=%d\n", r->server, alert.time_ns);
      }else {
        printf("ALERT server=%d rule=LOGIN time_ns=%lld\n", r->server, alert.time_ns);
      }
    }
    
  }
  
  /* STUDENT_END engine_process */
}
void engine_destroy(Engine *e) {
  /* STUDENT_BEGIN engine_destroy */
  /* TODO: implement engine_destroy. See lab.h and README.md. */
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
  /* TODO: implement audit_read_loop. See lab.h and README.md. */
  (void)fd;
  return 1;
  /* STUDENT_END audit_read_loop */
}
int audit_start(Audit *a) {
  /* STUDENT_BEGIN audit_start */
  /* TODO: implement audit_start. See lab.h and README.md. */
  (void)a;
  (void)audit_read_loop;
  return -1;
  /* STUDENT_END audit_start */
}
int audit_send(Audit *a, const Alert *event) {
  /* STUDENT_BEGIN audit_send */
  /* TODO: implement audit_send. See lab.h and README.md. */
  (void)a;
  (void)event;
  return -1;
  /* STUDENT_END audit_send */
}
int audit_finish(Audit *a) {
  /* STUDENT_BEGIN audit_finish */
  /* TODO: implement audit_finish. See lab.h and README.md. */
  (void)a;
  return -1;
  /* STUDENT_END audit_finish */
}
void *worker(void *p) {
  /* STUDENT_BEGIN worker */
  /* TODO: implement worker. See lab.h and README.md. */
  (void)p;
  return NULL;
  /* STUDENT_END worker */
}
int children_spawn(Children *c, int n, int port, int records, unsigned delay,
                   unsigned seed) {
  /* STUDENT_BEGIN children_spawn */
  /* TODO: implement children_spawn. See lab.h and README.md. */
  (void)c;
  (void)n;
  (void)port;
  (void)records;
  (void)delay;
  (void)seed;
  return -1;
  /* STUDENT_END children_spawn */
}
void children_poll(Children *c) {
  /* STUDENT_BEGIN children_poll */
  /* TODO: implement children_poll. See lab.h and README.md. */
  (void)c;
  /* STUDENT_END children_poll */
}
void children_stop(Children *c) {
  /* STUDENT_BEGIN children_stop */
  /* TODO: implement children_stop. See lab.h and README.md. */
  (void)c;
  /* STUDENT_END children_stop */
}
void children_join(Children *c) {
  /* STUDENT_BEGIN children_join */
  /* TODO: implement children_join. See lab.h and README.md. */
  (void)c;
  /* STUDENT_END children_join */
}
/* Provided callback adapter; queue_push copies the temporary input record. */
static int on_record(void *p, const Record *r) { return queue_push(p, r); }
int run_project(int n, int workers, size_t capacity, int records,
                unsigned delay, unsigned seed, unsigned work_us) {
  /* STUDENT_BEGIN run_project */
  /* TODO: implement run_project. See lab.h and README.md. */
  (void)n;
  (void)workers;
  (void)capacity;
  (void)records;
  (void)delay;
  (void)seed;
  (void)work_us;
  (void)on_record;
  fprintf(stderr, "TODO: implement run_project\n");
  return 1;
  /* STUDENT_END run_project */
}
