#include "lab.h"
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <string.h>
static long number(const char *s,long low,long high){char *e;errno=0;long v=strtol(s,&e,10);if(errno||*e||e==s||v<low||v>high){fprintf(stderr,"Invalid number: %s\n",s);exit(2);}return v;}
int main(int argc,char **argv){if(argc!=8){fprintf(stderr,"Usage: %s SERVERS WORKERS CAPACITY RECORDS_PER_SERVER DELAY_US SEED WORK_US\nRun from the project directory. WORK_US is a test-only processing delay (0 for benchmarks).\n",argv[0]);return 2;}return run_project((int)number(argv[1],1,10),(int)number(argv[2],1,64),(size_t)number(argv[3],1,1000000),(int)number(argv[4],0,10000000),(unsigned)number(argv[5],0,1000000),(unsigned)number(argv[6],0,2147483647),(unsigned)number(argv[7],0,100000));}
