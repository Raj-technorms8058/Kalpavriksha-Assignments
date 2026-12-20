#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <string.h>
#include <ctype.h>
#include <limits.h>
#include <errno.h>

#define BUFFER 1200000
#define _POSIX_C_SOURCE 200809L

enum{
MIN_ELEMENTS=1,
MAX_ELEMENTS=100000,
MIN_THREADS=1,
MAX_THREADS=10,
MIN_CAPACITY=1,
MAX_CAPACITY=1000
};

typedef enum{
FAILURE,
SUCCESS
}Result;

typedef struct{
int *data;
int capacity;
int front;
int rear;
int count;
int closed;
int consumed_count;
long long sum;
pthread_mutex_t mutex;
pthread_cond_t not_full;
pthread_cond_t not_empty;
}Buffer;

typedef struct{
Buffer* buffer;
int* values;
int start;
int end;
}ProducerArgs;

int readline(char* input,int size){
if(fgets(input,size,stdin)==NULL){
if(feof(stdin)){
return 0;
}
return -1;
}

if(strchr(input,'\n')==NULL){
int ch=getchar();

if(ch!=EOF && ch!='\n'){
while((ch=getchar())!='\n' && ch!=EOF);
return -1;
}
}

input[strcspn(input,"\r\n")]='\0';

return 1;
}

int isValidRange(long value,long min,long max){
return value>=min && value<=max;
}

int readValues(int* values,int count){
char input[BUFFER];
char* ptr;
char* endptr;
long value;

if(readline(input,BUFFER)!=1){
return FAILURE;
}

ptr=input;

for(int i=0;i<count;i++){
while(isspace((unsigned char)*ptr)){
ptr++;
}

if(*ptr=='\0'){
return FAILURE;
}

errno=0;
value=strtol(ptr,&endptr,10);

if(ptr==endptr || errno==ERANGE ||
value<1 || value>INT_MAX){
return FAILURE;
}

if(*endptr!='\0' &&
!isspace((unsigned char)*endptr)){
return FAILURE;
}

values[i]=(int)value;
ptr=endptr;
}

while(isspace((unsigned char)*ptr)){
ptr++;
}

if(*ptr!='\0'){
return FAILURE;
}

return SUCCESS;
}

int initializeBuffer(Buffer* b,int capacity){
b->data=(int*)malloc(capacity*sizeof(int));

if(b->data==NULL){
return FAILURE;
}

b->capacity=capacity;
b->front=0;
b->rear=0;
b->count=0;
b->closed=0;
b->consumed_count=0;
b->sum=0;

if(pthread_mutex_init(&b->mutex,NULL)!=0){
free(b->data);
return FAILURE;
}

if(pthread_cond_init(&b->not_full,NULL)!=0){
pthread_mutex_destroy(&b->mutex);
free(b->data);
return FAILURE;
}

if(pthread_cond_init(&b->not_empty,NULL)!=0){
pthread_cond_destroy(&b->not_full);
pthread_mutex_destroy(&b->mutex);
free(b->data);
return FAILURE;
}

return SUCCESS;
}

int insert(Buffer* b,int value){
pthread_mutex_lock(&b->mutex);

while(b->count==b->capacity && !b->closed){
pthread_cond_wait(&b->not_full,&b->mutex);
}

if(b->closed){
pthread_mutex_unlock(&b->mutex);
return FAILURE;
}

b->data[b->rear]=value;
b->rear=(b->rear+1)%b->capacity;
b->count++;

pthread_cond_signal(&b->not_empty);

pthread_mutex_unlock(&b->mutex);

return SUCCESS;
}

int removeItem(Buffer* b,int* value){
pthread_mutex_lock(&b->mutex);

while(b->count==0 && !b->closed){
pthread_cond_wait(&b->not_empty,&b->mutex);
}

if(b->count==0 && b->closed){
pthread_mutex_unlock(&b->mutex);
return FAILURE;
}

*value=b->data[b->front];
b->front=(b->front+1)%b->capacity;
b->count--;

pthread_cond_signal(&b->not_full);

pthread_mutex_unlock(&b->mutex);

return SUCCESS;
}

void* produce(void* arg){
ProducerArgs* args=(ProducerArgs*)arg;

for(int i=args->start;i<args->end;i++){
if(insert(args->buffer,args->values[i])==FAILURE){
break;
}
}

return NULL;
}

void* consume(void* arg){
Buffer* b=(Buffer*)arg;

int value;
int count=0;
long long sum=0;

while(removeItem(b,&value)==SUCCESS){
count++;
sum+=value;
}

pthread_mutex_lock(&b->mutex);

b->consumed_count+=count;
b->sum+=sum;

pthread_mutex_unlock(&b->mutex);

return NULL;
}

void closeBuffer(Buffer* b){
pthread_mutex_lock(&b->mutex);

b->closed=1;

pthread_cond_broadcast(&b->not_empty);
pthread_cond_broadcast(&b->not_full);

pthread_mutex_unlock(&b->mutex);
}

void destroyBuffer(Buffer* b){
pthread_cond_destroy(&b->not_full);
pthread_cond_destroy(&b->not_empty);
pthread_mutex_destroy(&b->mutex);

free(b->data);
b->data=NULL;
}

void assignWork(ProducerArgs* args,Buffer* b,int* values,int n,int p){
int portion=n/p;
int extra=n%p;
int start=0;

for(int i=0;i<p;i++){
args[i].buffer=b;
args[i].values=values;
args[i].start=start;
args[i].end=start+portion+(i<extra);
start=args[i].end;
}
}

int runThreads(Buffer* b,int* values,int n,int p,int c){
pthread_t producers[MAX_THREADS];
pthread_t consumers[MAX_THREADS];

ProducerArgs args[MAX_THREADS];

int created_producers=0;
int created_consumers=0;
int result=SUCCESS;

assignWork(args,b,values,n,p);

for(int i=0;i<c;i++){
if(pthread_create(&consumers[i],NULL,consume,b)!=0){
result=FAILURE;
break;
}

created_consumers++;
}

if(result==SUCCESS){
for(int i=0;i<p;i++){
if(pthread_create(&producers[i],NULL,produce,&args[i])!=0){
result=FAILURE;
break;
}

created_producers++;
}
}

for(int i=0;i<created_producers;i++){
if(pthread_join(producers[i],NULL)!=0){
result=FAILURE;
}
}

closeBuffer(b);

for(int i=0;i<created_consumers;i++){
if(pthread_join(consumers[i],NULL)!=0){
result=FAILURE;
}
}

return result;
}

int main(void){
int header[4];

if(readValues(header,4)==FAILURE){
printf("Error: Invalid input.\n");
return 1;
}

int n=header[0];
int p=header[1];
int c=header[2];
int s=header[3];

if(!isValidRange(n,MIN_ELEMENTS,MAX_ELEMENTS) ||
!isValidRange(p,MIN_THREADS,MAX_THREADS) ||
!isValidRange(c,MIN_THREADS,MAX_THREADS) ||
!isValidRange(s,MIN_CAPACITY,MAX_CAPACITY)){
printf("Error: Invalid input.\n");
return 1;
}

int* values=(int*)malloc(n*sizeof(int));

if(values==NULL){
printf("Error: Memory allocation failed.\n");
return 1;
}

if(readValues(values,n)==FAILURE){
printf("Error: Invalid input.\n");
free(values);
return 1;
}

Buffer b;

if(initializeBuffer(&b,s)==FAILURE){
printf("Error: Buffer initialization failed.\n");
free(values);
return 1;
}

if(runThreads(&b,values,n,p,c)==FAILURE){
printf("Error: Thread creation or joining failed.\n");
destroyBuffer(&b);
free(values);
return 1;
}

printf("Total elements consumed: %d\n",b.consumed_count);
printf("Sum of elements: %lld\n",b.sum);

destroyBuffer(&b);
free(values);

return 0;
}