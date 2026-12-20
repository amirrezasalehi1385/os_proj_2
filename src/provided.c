#define _POSIX_C_SOURCE 200809L
#include "lab.h"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

typedef struct { struct Input *in; int fd; pthread_t tid; int started; } Conn;
struct Input { int listener, expected, n, started; pthread_t acceptor; pthread_mutex_t lock;
    atomic_int stopping, done, failed; Conn c[MAX_SERVERS]; RecordCallback cb; void *arg; };
int64_t monotonic_ns(void *unused) { (void)unused; struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return (int64_t)t.tv_sec*NS+t.tv_nsec; }
void sleep_us(unsigned us) { struct timespec t={us/1000000, (long)(us%1000000)*1000}; while(nanosleep(&t,&t)<0 && errno==EINTR){} }
/* Wire framing and validation are supplied; malformed/oversize records are rejected. */
static int parse(char *line, Record *r) {
    char *f[5]; f[0]=line;
    for(int i=1;i<5;i++){ char *p=strchr(f[i-1],'|'); if(!p)return 0; *p=0; f[i]=p+1; }
    if(strchr(f[4],'|'))return 0;
    int id; char extra; if(sscanf(f[1],"srv-%d%c",&id,&extra)!=1 || id<1 || id>MAX_SERVERS)return 0;
    if(strlen(f[0])>=sizeof r->timestamp || strlen(f[2])>=sizeof r->service || strlen(f[3])>=sizeof r->severity || strlen(f[4])>=sizeof r->message)return 0;
    memset(r,0,sizeof *r); r->server=id; strcpy(r->timestamp,f[0]); strcpy(r->service,f[2]); strcpy(r->severity,f[3]); strcpy(r->message,f[4]); return 1;
}
static void *reader(void *p) {
    Conn *c=p; Input *in=c->in; char buf[1024], line[512]; size_t len=0; int discard=0;
    for(;;){ if(atomic_load(&in->stopping))break;
        ssize_t n=recv(c->fd,buf,sizeof buf,0); if(n<0 && errno==EINTR)continue;
        if(n<=0){if(n<0 && !atomic_load(&in->stopping))atomic_store(&in->failed,1); break;}
        for(ssize_t i=0;i<n;i++){
            if(atomic_load(&in->stopping))break;
            if(buf[i]=='\n'){ if(!discard){ line[len]=0; Record r; if(parse(line,&r) && r.server<=in->expected)in->cb(in->arg,&r); else atomic_store(&in->failed,1); } else atomic_store(&in->failed,1); len=0; discard=0; }
            else if(buf[i]=='\0')discard=1;
            else if(!discard){if(len+1<sizeof line)line[len++]=buf[i];else discard=1;}
        }
    }
    if((len || discard) && !atomic_load(&in->stopping))atomic_store(&in->failed,1);
    pthread_mutex_lock(&in->lock); close(c->fd); c->fd=-1; pthread_mutex_unlock(&in->lock); return NULL;
}
static void *accept_loop(void *p){ Input *in=p;
    while(in->n<in->expected && !atomic_load(&in->stopping)){
        struct pollfd f={in->listener,POLLIN,0}; int rc=poll(&f,1,50); if(rc<0 && errno==EINTR)continue; if(rc<0){atomic_store(&in->failed,1);break;} if(!rc)continue;
        int fd=accept(in->listener,NULL,NULL); if(fd<0){if(errno==EINTR||errno==EAGAIN||errno==EWOULDBLOCK)continue;atomic_store(&in->failed,1);break;}
        pthread_mutex_lock(&in->lock);
        if(atomic_load(&in->stopping)){close(fd);pthread_mutex_unlock(&in->lock);break;}
        Conn *c=&in->c[in->n++]; c->fd=fd;c->in=in;
        if(pthread_create(&c->tid,NULL,reader,c)){close(fd);c->fd=-1;atomic_store(&in->failed,1);}else c->started=1;
        pthread_mutex_unlock(&in->lock);
        if(atomic_load(&in->failed))break;
    }
    for(int i=0;i<in->n;i++)if(in->c[i].started)pthread_join(in->c[i].tid,NULL);
    atomic_store(&in->done,1);return NULL;
}
Input *input_open(int n,int *port){ if(n<1||n>MAX_SERVERS)return NULL; Input *in=calloc(1,sizeof *in); if(!in)return NULL;
    atomic_init(&in->stopping,0);atomic_init(&in->done,0);atomic_init(&in->failed,0);
    in->expected=n;in->listener=socket(AF_INET,SOCK_STREAM,0); if(in->listener<0){free(in);return NULL;}
    if(fcntl(in->listener,F_SETFD,FD_CLOEXEC)<0 || fcntl(in->listener,F_SETFL,O_NONBLOCK)<0)goto fail;
    struct sockaddr_in a={.sin_family=AF_INET,.sin_addr.s_addr=htonl(INADDR_LOOPBACK),.sin_port=0};socklen_t l=sizeof a;
    if(bind(in->listener,(struct sockaddr*)&a,sizeof a)<0||listen(in->listener,MAX_SERVERS)<0||getsockname(in->listener,(struct sockaddr*)&a,&l)<0)goto fail;
    if(pthread_mutex_init(&in->lock,NULL))goto fail;
    *port=ntohs(a.sin_port);return in;
fail:close(in->listener);free(in);return NULL;
}
int input_start(Input *in,RecordCallback cb,void *arg){in->cb=cb;in->arg=arg; if(pthread_create(&in->acceptor,NULL,accept_loop,in))return -1;in->started=1;return 0;}
int input_done(Input *in){return atomic_load(&in->done);}
int input_failed(Input *in){return atomic_load(&in->failed);}
void stop_input(Input *in){atomic_store(&in->stopping,1);pthread_mutex_lock(&in->lock);for(int i=0;i<in->n;i++)if(in->c[i].fd>=0)shutdown(in->c[i].fd,SHUT_RDWR);pthread_mutex_unlock(&in->lock);}
void join_input(Input *in){if(in->started){pthread_join(in->acceptor,NULL);in->started=0;}}
void input_free(Input *in){close(in->listener);pthread_mutex_destroy(&in->lock);free(in);}
void print_summary(const Queue *q,const Engine *e,int interrupted,int failed,double sec,double cpu,long rss){
    uint64_t total=0; for(int i=0;i<MAX_SERVERS;i++){const Stats *s=&e->server[i];total+=s->total;printf("SERVER %d total=%llu errors=%llu warns=%llu error_alerts=%llu error_suppressed=%llu login_alerts=%llu login_suppressed=%llu\n",i+1,(unsigned long long)s->total,(unsigned long long)s->errors,(unsigned long long)s->warns,(unsigned long long)s->rules[0].alerts,(unsigned long long)s->rules[0].suppressed,(unsigned long long)s->rules[1].alerts,(unsigned long long)s->rules[1].suppressed);}
    printf("SUMMARY accepted=%llu processed=%llu peak=%zu interrupted=%d failed=%d seconds=%.6f cpu_seconds=%.6f rss_kb=%ld\n",(unsigned long long)q->accepted,(unsigned long long)total,q->peak,interrupted,failed,sec,cpu,rss);fflush(stdout);
}
