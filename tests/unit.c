#include "lab.h"
#include <stdio.h>
#include <string.h>
#define CHECK(x) do { if(!(x)){fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x);return 1;} }while(0)
int main(void){
    Queue q; Record r={0},out;
    CHECK(queue_init(&q,5)==0);
    for(int i=1;i<=5;i++){r.server=i;strcpy(r.severity,i==1?"INFO":"ERROR");CHECK(queue_push(&q,&r));}
    queue_close(&q);const int order[]={2,3,4,1,5};
    for(int i=0;i<5;i++)CHECK(queue_pop(&q,&out)&&out.server==order[i]);
    CHECK(queue_pop(&q,&out)==0);queue_destroy(&q);puts("Public priority and fairness test passed.");return 0;
}
