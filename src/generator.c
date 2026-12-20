#define _POSIX_C_SOURCE 200809L
#include <arpa/inet.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include <time.h>
/* Compatible TCP interface. Set OSLAB_WORKLOAD=rich for diverse records.
 * loggen --stdout ID RECORDS SEED exports the same rich workload offline. */
static uint32_t next(uint32_t *s){*s^=*s<<13;*s^=*s>>17;*s^=*s<<5;return *s;}
static int send_all(int fd,const char *p,size_t n){while(n){ssize_t k=send(fd,p,n,MSG_NOSIGNAL);if(k<0&&errno==EINTR)continue;if(k<=0)return -1;p+=k;n-=(size_t)k;}return 0;}
static const char *services[]={"kernel","storage","database","network","systemd","web","backup","cache","worker","scheduler","filesystem","monitor"};
static const char *messages[3][12]={
 {"Disk I/O error","Write failed","Connection pool exhausted","Connection reset","Service exited unexpectedly","Upstream request failed","Backup verification failed","Cache backend unavailable","Task execution failed","Job dispatch failed","Filesystem read failed","Health check failed"},
 {"Memory pressure detected","Disk usage high","Slow query detected","Packet retransmission","Service restart scheduled","Request queue growing","Backup running slowly","Cache eviction rate high","Worker backlog growing","Job start delayed","Descriptor usage high","Health check slow"},
 {"Device initialized","Write completed","Transaction committed","Connection established","Service started","Request completed","Backup completed","Cache refreshed","Task completed","Job scheduled","File closed","Health check passed"}};
static long arg(const char*s,long lo,long hi){char *end;errno=0;long v=strtol(s,&end,10);if(errno||end==s||*end||v<lo||v>hi){fprintf(stderr,"invalid argument: %s\n",s);exit(2);}return v;}
int main(int argc,char **argv){
 int offline=argc==5&&!strcmp(argv[1],"--stdout");if(!offline&&argc!=6){fprintf(stderr,"Usage: loggen PORT ID RECORDS DELAY_US SEED | loggen --stdout ID RECORDS SEED\n");return 2;}
 int id=(int)arg(argv[2],1,10),n=(int)arg(argv[3],0,10000000);unsigned delay=offline?0:(unsigned)arg(argv[4],0,1000000);uint32_t s=(uint32_t)arg(argv[offline?4:5],0,2147483647)^((uint32_t)id*0x9e3779b9u);if(!s)s=1;
 uint32_t extra=s^0xa5a5a5a5u;if(!extra)extra=1;const char *mode=getenv("OSLAB_WORKLOAD");int rich=offline||(mode&&!strcmp(mode,"rich"));int fd=-1;
 if(!offline){int port=(int)arg(argv[1],1,65535);fd=socket(AF_INET,SOCK_STREAM,0);if(fd<0)return 1;struct sockaddr_in a={.sin_family=AF_INET,.sin_port=htons((unsigned short)port),.sin_addr.s_addr=htonl(INADDR_LOOPBACK)};if(connect(fd,(struct sockaddr*)&a,sizeof a)<0){close(fd);return 1;}}
 for(int i=0;i<n;i++){
  unsigned k=next(&s)%10;int level=k<4?0:k<7?1:2,login=k>=4&&k<6;const char *sev=level==0?"ERROR":level==1?"WARN":"INFO";char line[256];int len;
  if(!rich)len=snprintf(line,sizeof line,"2026-10-01T08:24:35Z|srv-%02d|%s|%s|%s\n",id,login?"auth":"app",sev,login?"Login failed":k<4?"Operation failed":"Operation completed");
  else {uint32_t v=next(&extra);unsigned j=v%12,t=(unsigned)i%86400;
   if(login)len=snprintf(line,sizeof line,"2026-10-01T%02u:%02u:%02uZ|srv-%02d|auth|WARN|Login failed\n",t/3600,t/60%60,t%60,id);
   else len=snprintf(line,sizeof line,"2026-10-01T%02u:%02u:%02uZ|srv-%02d|%s|%s|%s event=%08d code=%03u\n",t/3600,t/60%60,t%60,id,services[j],sev,messages[level][j],i,(unsigned)((v>>8)%1000));}
  if(len<0||(size_t)len>=sizeof line||(offline?fwrite(line,1,(size_t)len,stdout)!=(size_t)len:send_all(fd,line,(size_t)len)<0)){if(fd>=0)close(fd);return 1;}
  if(delay){struct timespec t={delay/1000000,(long)(delay%1000000)*1000};while(nanosleep(&t,&t)<0&&errno==EINTR){}}
 }if(fd>=0)close(fd);return offline&&fflush(stdout)==EOF?1:0;
}
