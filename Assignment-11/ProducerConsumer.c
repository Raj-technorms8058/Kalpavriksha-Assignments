#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <string.h>
#include <ctype.h>
#include <limits.h>
#include <errno.h>

#define BUFFER 1200000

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

Result readline(char* input,int size){
    if(fgets(input,size,stdin)==NULL){
        fprintf(stderr,"Error: Unable to read input.\n");
        return FAILURE;
    }

    if(strchr(input,'\n')==NULL){
        int ch=getchar();

        if(ch!=EOF && ch!='\n'){
            while((ch=getchar())!='\n' && ch!=EOF);
            fprintf(stderr,"Error: Input line exceeds maximum allowed length.\n");
            return FAILURE;
        }
    }

    input[strcspn(input,"\r\n")]='\0';
    return SUCCESS;
}

int isValidRange(long value,long min,long max){
    return value>=min && value<=max;
}

Result readValues(int* values,int count){
    char* input=(char*)malloc(BUFFER);
    char* ptr;
    char* endptr;
    long value;

    if(input==NULL){
        fprintf(stderr,"Error: Memory allocation failed for input buffer.\n");
        return FAILURE;
    }

    if(readline(input,BUFFER)!=SUCCESS){
        free(input);
        return FAILURE;
    }

    ptr=input;

    for(int i=0;i<count;i++){
        while(isspace((unsigned char)*ptr)){
            ptr++;
        }

        if(*ptr=='\0'){
            fprintf(stderr,"Error: Insufficient number of input elements.\n");
            free(input);
            return FAILURE;
        }

        errno=0;
        value=strtol(ptr,&endptr,10);

        if(ptr==endptr || errno==ERANGE ||
        value<1 || value>INT_MAX){
            fprintf(stderr,"Error: Invalid integer value at element %d.\n",i+1);
            free(input);
            return FAILURE;
        }

        if(*endptr!='\0' &&
        !isspace(*endptr)){
            fprintf(stderr,"Error: Invalid character after element %d.\n",i+1);
            free(input);
            return FAILURE;
        }

        values[i]=(int)value;
        ptr=endptr;
    }

    while(isspace((unsigned char)*ptr)){
        ptr++;
    }

    if(*ptr!='\0'){
        fprintf(stderr,"Error: More input elements provided than expected.\n");
        free(input);
        return FAILURE;
    }

    free(input);
    return SUCCESS;
}

Result initializeBuffer(Buffer* b,int capacity){
    b->data=(int*)malloc(capacity*sizeof(int));

    if(b->data==NULL){
        fprintf(stderr,"Error: Memory allocation failed for shared buffer.\n");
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
        fprintf(stderr,"Error: Failed to initialize buffer mutex.\n");
        return FAILURE;
    }

    if(pthread_cond_init(&b->not_full,NULL)!=0){
        fprintf(stderr,"Error: Failed to initialize not_full condition variable.\n");
        pthread_mutex_destroy(&b->mutex);
        return FAILURE;
    }

    if(pthread_cond_init(&b->not_empty,NULL)!=0){
        fprintf(stderr,"Error: Failed to initialize not_empty condition variable.\n");
        pthread_cond_destroy(&b->not_full);
        pthread_mutex_destroy(&b->mutex);
        return FAILURE;
    }

    return SUCCESS;
}

Result insert(Buffer* b,int value){
    pthread_mutex_lock(&b->mutex);

    // Wait if the buffer is full until a consumer removes an element.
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

Result removeItem(Buffer* b,int* value){
    pthread_mutex_lock(&b->mutex);

    // Wait if the buffer is empty until a producer inserts an element.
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

    // Close the buffer and notify all waiting producer and consumer threads.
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

Result runThreads(Buffer* b,int* values,int n,int p,int c){
    pthread_t producers[MAX_THREADS];
    pthread_t consumers[MAX_THREADS];
    ProducerArgs args[MAX_THREADS];

    int created_producers=0;
    int created_consumers=0;
    Result result=SUCCESS;

    assignWork(args,b,values,n,p);

    for(int i=0;i<c;i++){
        if(pthread_create(&consumers[i],NULL,consume,b)!=0){
            fprintf(stderr,"Error: Failed to create consumer thread %d.\n",i+1);
            result=FAILURE;
            break;
        }

        created_consumers++;
    }

    if(result==SUCCESS){
        for(int i=0;i<p;i++){
            if(pthread_create(&producers[i],NULL,produce,&args[i])!=0){
                fprintf(stderr,"Error: Failed to create producer thread %d.\n",i+1);
                result=FAILURE;
                break;
            }

            created_producers++;
        }
    }

    for(int i=0;i<created_producers;i++){
        if(pthread_join(producers[i],NULL)!=0){
            fprintf(stderr,"Error: Failed to join producer thread %d.\n",i+1);
            result=FAILURE;
        }
    }

    closeBuffer(b);

    for(int i=0;i<created_consumers;i++){
        if(pthread_join(consumers[i],NULL)!=0){
            fprintf(stderr,"Error: Failed to join consumer thread %d.\n",i+1);
            result=FAILURE;
        }
    }

    return result;
}

int main(void){
    int header[4];
    int* values=NULL;
    Buffer b;
    int buffer_initialized=0;
    Result result=SUCCESS;

    b.data=NULL;

    if(readValues(header,4)==FAILURE){
        fprintf(stderr,"Error: Expected four header values: elements, producers, consumers and buffer capacity.\n");
        result=FAILURE;
        goto cleanup;
    }

    int n=header[0];
    int p=header[1];
    int c=header[2];
    int s=header[3];

    if(!isValidRange(n,MIN_ELEMENTS,MAX_ELEMENTS)){
        fprintf(stderr,"Error: Number of elements must be between %d and %d.\n",MIN_ELEMENTS,MAX_ELEMENTS);
        result=FAILURE;
        goto cleanup;
    }

    if(!isValidRange(p,MIN_THREADS,MAX_THREADS)){
        fprintf(stderr,"Error: Number of producers must be between %d and %d.\n",MIN_THREADS,MAX_THREADS);
        result=FAILURE;
        goto cleanup;
    }

    if(!isValidRange(c,MIN_THREADS,MAX_THREADS)){
        fprintf(stderr,"Error: Number of consumers must be between %d and %d.\n",MIN_THREADS,MAX_THREADS);
        result=FAILURE;
        goto cleanup;
    }

    if(!isValidRange(s,MIN_CAPACITY,MAX_CAPACITY)){
        fprintf(stderr,"Error: Buffer capacity must be between %d and %d.\n",MIN_CAPACITY,MAX_CAPACITY);
        result=FAILURE;
        goto cleanup;
    }

    values=(int*)malloc(n*sizeof(int));

    if(values==NULL){
        fprintf(stderr,"Error: Memory allocation failed for input elements.\n");
        result=FAILURE;
        goto cleanup;
    }

    if(readValues(values,n)==FAILURE){
        fprintf(stderr,"Error: Failed to read the required %d elements.\n",n);
        result=FAILURE;
        goto cleanup;
    }

    if(initializeBuffer(&b,s)==FAILURE){
        result=FAILURE;
        goto cleanup;
    }

    buffer_initialized=1;

    if(runThreads(&b,values,n,p,c)==FAILURE){
        fprintf(stderr,"Error: Producer-consumer execution failed.\n");
        result=FAILURE;
        goto cleanup;
    }

    printf("Total elements consumed: %d\n",b.consumed_count);
    printf("Sum of elements: %lld\n",b.sum);

    cleanup:

    if(buffer_initialized){
        destroyBuffer(&b);
    }
    else{
        free(b.data);
    }

    free(values);

    return result==SUCCESS?0:1;
}