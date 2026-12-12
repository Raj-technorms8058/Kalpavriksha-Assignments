#include<stdio.h>
#include<stdlib.h>
#include<string.h>

#define MAX 100
#define HASH_SIZE 211
#define NAME_SIZE 50
#define LINE_SIZE 200

typedef enum{READY, RUNNING, WAITING, TERMINATED}State;

typedef struct PCB{
    char name[NAME_SIZE];
    int pid;
    int burst;
    int io_start;
    int io_duration;
    State state;
    int executed;
    int io_done;
    int io_end_time;
    int completion;
    int killed;
}PCB;

typedef struct HashMap{
    int capacity;
    PCB **table;
}HashMap;

typedef struct QueueNode{
    PCB *process;
    struct QueueNode *next;
}QueueNode;

typedef struct Queue{
    QueueNode *front;
    QueueNode *rear;
}Queue;

typedef struct KillEvent{
    int pid;
    int time;
    int processed;
}KillEvent;

typedef struct Scheduler{
    PCB *processes;
    KillEvent *events;
    int *waitingTimes;
    HashMap map;
    Queue ready,waiting;
    int n,k;
}Scheduler;

int hashFunction(int pid,int capacity){
    return (pid%capacity+capacity)%capacity;
}

int initHashMap(HashMap *map,int capacity){
    map->capacity=capacity;
    map->table=calloc(capacity,sizeof(PCB *));
    if(map->table==NULL){
        return 0;
    }
    return 1;
}

int insert(HashMap *map,PCB *p){
    int index=hashFunction(p->pid,map->capacity);
    for(int i=0;i<map->capacity;i++){
        int pos=(index+i)%map->capacity;
        if(map->table[pos]==NULL){
            map->table[pos]=p;
            return 1;
        }
    }
    return 0;
}

PCB *search(HashMap *map,int pid){
    int index=hashFunction(pid,map->capacity);
    for(int i=0;i<map->capacity;i++){
        int pos=(index+i)%map->capacity;
        if(map->table[pos]==NULL){
            return NULL;
        }
        if(map->table[pos]->pid==pid){
            return map->table[pos];
        }
    }
    return NULL;
}

void initQueue(Queue *q){
    q->front=NULL;
    q->rear=NULL;
}

int isEmpty(Queue *q){
    return q->front==NULL;
}

int enqueue(Queue *q,PCB *p){
    QueueNode *node=malloc(sizeof(QueueNode));
    if(node==NULL){
        return 0;
    }
    node->process=p;
    node->next=NULL;
    if(isEmpty(q)){
        q->front=node;
        q->rear=node;
    }else{
        q->rear->next=node;
        q->rear=node;
    }
    return 1;
}

PCB *dequeue(Queue *q){
    if(isEmpty(q)){
        return NULL;
    }
    QueueNode *temp=q->front;
    PCB *p=temp->process;
    q->front=q->front->next;
    if(q->front==NULL){
        q->rear=NULL;
    }
    free(temp);
    return p;
}

void removeProcess(Queue *q,int pid){
    QueueNode *current=q->front;
    QueueNode *prev=NULL;
    while(current!=NULL){
        if(current->process->pid==pid){
            if(prev==NULL){
                q->front=current->next;
            }
            else{
                prev->next=current->next;
            }
            if(current==q->rear){
                q->rear=prev;
            }
            free(current);
            return;
        }
        prev=current;
        current=current->next;
    }
}

void clearQueue(Queue *q){
    while(!isEmpty(q)){
        dequeue(q);
    }
}

void cleanup(Scheduler *s){
    clearQueue(&s->ready);
    clearQueue(&s->waiting);
    free(s->map.table);
    free(s->processes);
    free(s->events);
    free(s->waitingTimes);
    s->map.table=NULL;
    s->processes=NULL;
    s->events=NULL;
    s->waitingTimes=NULL;
}

int parseTimeField(char *field,int *value){
    char *end;
    if(strcmp(field,"-")==0){
        *value=0;
        return 1;
    }
    long number=strtol(field,&end,10);
    if(*field=='\0' || *end!='\0'){
        return 0;
    }
    if(number<0 || number>2147483647){
        return 0;
    }
    *value=(int)number;
    return 1;
}

int readLine(char *line,int size){
    if(fgets(line,size,stdin)==NULL){
        return 0;
    }
    if(strchr(line,'\n')==NULL){
        int ch=getchar();
        if(ch!=EOF){
            if(ch!='\n'){
                while(ch!='\n' && ch!=EOF){
                    ch=getchar();
                }
                return -1;
            }
        }
    }
    return 1;
}

void trimSpaces(char *line){
    int start=0;
    int end=strlen(line)-1;
    while(line[start]==' ' || line[start]=='\t' || line[start]=='\r'){
        start++;
    }
    while(end>=start && (line[end]==' ' || line[end]=='\t' || line[end]=='\r')){
        line[end--]='\0';
    }
    if(start>0){
        memmove(line,line+start,end-start+2);
    }
}

int parseProcessLine(Scheduler *s,char *line){
    char name[NAME_SIZE];
    char ioStartText[20];
    char ioDurationText[20];
    char extra[2];
    int pid,burst;
    int ioStart,ioDuration;
    int count=sscanf(line,"%49s %d %d %19s %19s %1s",name,&pid,&burst,ioStartText,ioDurationText,extra);
    if(count!=5 || s->n>=MAX){
        printf("Invalid process input.\n");
        return 0;
    }
    if(!parseTimeField(ioStartText,&ioStart) || !parseTimeField(ioDurationText,&ioDuration)){
        printf("Invalid I/O details.\n");
        return 0;
    }
    if(pid<=0 || burst<=0 || (ioDuration>0 && (ioStart<=0 || ioStart>=burst)) || (ioDuration==0 && ioStart!=0) || search(&s->map,pid)!=NULL){
        printf("Invalid or duplicate process details.\n");
        return 0;
    }
    PCB *p=&s->processes[s->n];
    strcpy(p->name,name);
    p->pid=pid;
    p->burst=burst;
    p->io_start=ioStart;
    p->io_duration=ioDuration;
    p->state=READY;
    p->executed=0;
    p->io_done=(ioDuration==0);
    p->io_end_time=-1;
    p->completion=0;
    p->killed=0;
    if(!enqueue(&s->ready,p)){
        printf("Memory allocation failed.\n");
        return 0;
    }
    if(!insert(&s->map,p)){
        removeProcess(&s->ready,p->pid);
        printf("HashMap is full.\n");
        return 0;
    }
    s->n++;
    return 1;
}

int parseKillLine(Scheduler *s,char *line){
    char first[NAME_SIZE];
    char extra[2];
    int pid,killTime;
    int count=sscanf(line,"%49s %d %d %1s",first,&pid,&killTime,extra);
    if(count!=3 || s->k>=MAX || pid<=0 || killTime<0 || strcmp(first,"KILL")!=0){
        printf("Invalid KILL event.\n");
        return 0;
    }
    s->events[s->k].pid=pid;
    s->events[s->k].time=killTime;
    s->events[s->k].processed=0;
    s->k++;
    return 1;
}

int inputProcesses(Scheduler *s){
    char line[LINE_SIZE];
    char first[NAME_SIZE];
    s->processes=calloc(MAX,sizeof(PCB));
    s->events=calloc(MAX,sizeof(KillEvent));
    s->waitingTimes=malloc(MAX*sizeof(int));
    if(s->processes==NULL || s->events==NULL || s->waitingTimes==NULL){
        printf("Memory allocation failed.\n");
        return 0;
    }
    if(!initHashMap(&s->map,HASH_SIZE)){
        printf("Memory allocation failed.\n");
        return 0;
    }
    for(int i=0;i<MAX;i++){
        s->waitingTimes[i]=-1;
    }
    printf("Enter process details and KILL events:\n");
    printf("NAME PID CPU_BURST IO_START IO_DURATION\n");
    printf("KILL PID TIME\n\n");
    while(1){
        int status=readLine(line,LINE_SIZE);
        if(status==0){
            break;
        }
        if(status==-1){
            printf("Line too long.\n");
            continue;
        }
        trimSpaces(line);
        if(line[0]=='\0'){
            continue;
        }
        if(sscanf(line,"%49s",first)!=1){
            continue;
        }
        if(strcmp(first,"KILL")==0){
            parseKillLine(s,line);
        }
        else{
            parseProcessLine(s,line);
        }
    }
    if(s->n==0){
        printf("No valid process details provided.\n");
        return 0;
    }
    for(int i=0;i<s->k;i++){
        if(search(&s->map,s->events[i].pid)==NULL){
            printf("KILL event contains an invalid PID.\n");
            s->events[i].processed=1;
        }
    }
    return 1;
}

void terminateProcess(Scheduler *s,PCB *p,int time,int killed){
    if(p->state==TERMINATED){
        return;
    }
    p->state=TERMINATED;
    p->killed=killed;
    p->completion=time;
    int index=(int)(p-s->processes);
    int turnaround=p->completion;
    if(killed){
        s->waitingTimes[index]=-1;
        printf("[TIME %d] PID %d (%s) KILLED\n",time,p->pid,p->name);
    }
    else{
        int waiting=turnaround-p->burst-p->io_duration;
        s->waitingTimes[index]=waiting;
        printf("[TIME %d] PID %d (%s) COMPLETED\n",time,p->pid,p->name);
    }
}

void handleKills(Scheduler *s,int time,PCB **running,int *active){
    for(int i=0;i<s->k;i++){
        if(s->events[i].processed || s->events[i].time>time){
            continue;
        }
        s->events[i].processed=1;
        PCB *p=search(&s->map,s->events[i].pid);
        if(p==NULL || p->state==TERMINATED){
            continue;
        }
        if(p->state==READY){
            removeProcess(&s->ready,p->pid);
        }
        else if(p->state==WAITING){
            removeProcess(&s->waiting,p->pid);
        }
        else if(p->state==RUNNING){
            *running=NULL;
        }
        terminateProcess(s,p,time,1);
        (*active)--;
    }
}

int completeIO(Scheduler *s,int time){
    QueueNode *current=s->waiting.front;
    QueueNode *prev=NULL;
    while(current!=NULL){
        QueueNode *next=current->next;
        PCB *p=current->process;
        if(p->io_end_time<=time){
            if(prev==NULL){
                s->waiting.front=next;
            }else{
                prev->next=next;
            }
            if(current==s->waiting.rear){
                s->waiting.rear=prev;
            }
            free(current);
            p->io_done=1;
            p->state=READY;
            if(!enqueue(&s->ready,p)){
                printf("Memory allocation failed.\n");
                return 0;
            }
            printf("[TIME %d] PID %d (%s) I/O COMPLETED\n",time,p->pid,p->name);
        }
        else{
            prev=current;
        }
        current=next;
    }
    return 1;
}

int simulateFCFS(Scheduler *s){
    int time=0;
    int active=s->n;
    PCB *running=NULL;
    printf("\n========== SIMULATION STARTED ==========\n");
    while(active>0){
        handleKills(s,time,&running,&active);
        if(!completeIO(s,time)){
            return 0;
        }
        if(running==NULL){
            running=dequeue(&s->ready);
            if(running!=NULL){
                running->state=RUNNING;
                printf("[TIME %d] PID %d RUNNING\n",time,running->pid);
            }
        }
        if(running!=NULL){
            PCB *p=running;
            p->executed++;
            printf("[TIME %d-%d] CPU: PID %d (%s) %d/%d\n",time,time+1,p->pid,p->name,p->executed,p->burst);
            if(p->executed==p->burst){
                running=NULL;
                terminateProcess(s,p,time+1,0);
                active--;
            }
            else if(!p->io_done && p->io_duration>0 && p->executed==p->io_start){
                running=NULL;
                p->state=WAITING;
                p->io_end_time=time+1+p->io_duration;
                if(!enqueue(&s->waiting,p)){
                    printf("Memory allocation failed.\n");
                    return 0;
                }
                printf("[TIME %d] PID %d (%s) I/O REQUEST\n",time+1,p->pid,p->name);
            }
        }
        else{
            printf("[TIME %d] CPU IDLE\n",time);
        }
        time++;
    }
    printf("\n========== SIMULATION COMPLETED ==========\n");
    return 1;
}

void display(Scheduler *s){
    int hasKilled=0;
    for(int i=0;i<s->n;i++){
        if(s->processes[i].killed){
            hasKilled=1;
            break;
        }
    }
    printf("\n========== SCHEDULING RESULTS ==========\n\n");
    if(hasKilled){
        printf("%-8s %-15s %-8s %-8s %-15s %-12s %-10s\n","PID","NAME","CPU","IO","STATUS","TURNAROUND","WAITING");
    }
    else{
        printf("%-8s %-15s %-8s %-8s %-12s %-10s\n","PID","NAME","CPU","IO","TURNAROUND","WAITING");
    }
    for(int i=0;i<s->n;i++){
        PCB *p=&s->processes[i];
        if(p->killed){
            char status[30];
            snprintf(status,sizeof(status),"KILLED at %d",p->completion);
            printf("%-8d %-15s %-8d %-8d %-15s %-12s %-10s\n",p->pid,p->name,p->burst,p->io_duration,status,"-","-");
        }
        else if(hasKilled){
            printf("%-8d %-15s %-8d %-8d %-15s %-12d %-10d\n",p->pid,p->name,p->burst,p->io_duration,"OK",p->completion,s->waitingTimes[i]);
        }
        else{
            printf("%-8d %-15s %-8d %-8d %-12d %-10d\n",p->pid,p->name,p->burst,p->io_duration,p->completion,s->waitingTimes[i]);
        }
    }
    printf("\n=========================================\n");
}

int main(){
    Scheduler s={0};
    initQueue(&s.ready);
    initQueue(&s.waiting);
    if(!inputProcesses(&s)){
        cleanup(&s);
        return 1;
    }
    if(!simulateFCFS(&s)){
        cleanup(&s);
        return 1;
    }
    display(&s);
    cleanup(&s);
    return 0;
}
