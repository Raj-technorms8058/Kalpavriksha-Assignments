#include<stdio.h>
#include<stdlib.h>
#include<string.h>

#define MAX 100
#define HASH_SIZE 211
#define NAME_SIZE 50
#define LINE_SIZE 200

typedef enum{
    READY,
    RUNNING,
    WAITING,
    TERMINATED
}State;

typedef struct PCB{
    char name[NAME_SIZE];
    int pid;
    int burst;
    int io_start;
    int io_duration;
    State state;
    int executed;
    int io_used;
    int io_done;
    int io_end_time;
    int io_begin_time;
    int turnaround;
    int completion;
    int waiting;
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

PCB *processes;
KillEvent *events;

HashMap map;
Queue ready,waiting,terminated;

int n=0,k=0;

int hashFunction(int pid,int capacity){
    return (pid%capacity+capacity)%capacity;
}

void initHashMap(HashMap *map,int capacity){
    map->capacity=capacity;
    map->table=calloc(capacity,sizeof(PCB *));

    if(map->table==NULL){
        printf("Memory allocation failed.\n");
        exit(1);
    }
}

void insert(HashMap *map,PCB *p){
    int index=hashFunction(p->pid,map->capacity);
    for(int i=0;i<map->capacity;i++){
        int pos=(index+i)%map->capacity;
        if(map->table[pos]==NULL){
            map->table[pos]=p;
            return;
        }
    }
    printf("HashMap is full.\n");
    exit(1);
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

void enqueue(Queue *q,PCB *p){
    QueueNode *node=malloc(sizeof(QueueNode));
    if(node==NULL){
        printf("Memory allocation failed.\n");
        exit(1);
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
        int ch;
        while((ch=getchar())!='\n' && ch!=EOF);
    }
    return 1;
}

void terminateProcess(PCB *p,int time,int killed){
    if(p->state==TERMINATED){
        return;
    }
    p->state=TERMINATED;
    p->killed=killed;
    p->completion=time;
    p->turnaround=time;

    if(killed){
        printf("[TIME %d] PID %d (%s) KILLED\n",time,p->pid,p->name);
    }
    else{
        printf("[TIME %d] PID %d (%s) COMPLETED\n",time,p->pid,p->name);
    }

    enqueue(&terminated,p);
}

void inputProcesses(){
    char line[LINE_SIZE];
    char first[NAME_SIZE];
    char ioStartText[20];
    char ioDurationText[20];
    char extra[2];

    int pid,burst;
    int ioStart,ioDuration;
    processes=calloc(MAX,sizeof(PCB));
    events=calloc(MAX,sizeof(KillEvent));

    if(processes==NULL || events==NULL){
        printf("Memory allocation failed.\n");
        exit(1);
    }
    initHashMap(&map,HASH_SIZE);

    printf("Enter process details and KILL events:\n");
    printf("NAME PID CPU_BURST IO_START IO_DURATION\n");
    printf("KILL PID TIME\n\n");

    while(readLine(line,LINE_SIZE)){
        if(line[0]=='\n' || line[0]=='\r'){
            continue;
        }
        if(sscanf(line,"%49s",first)!=1){
            continue;
        }

        if(strcmp(first,"KILL")==0){
            int count=sscanf(line,"%49s %d %d %1s",first,&pid,&burst,extra);
            if(count!=3 || k>=MAX || pid<=0 || burst<0){
                printf("Invalid KILL event.\n");
                exit(1);
            }

            events[k].pid=pid;
            events[k].time=burst;
            events[k].processed=0;
            k++;
            continue;
        }

        int count=sscanf(line,"%49s %d %d %19s %19s %1s",first,&pid,&burst,ioStartText,ioDurationText,extra);

        if(count!=5 || n>=MAX){
            printf("Invalid process input.\n");
            exit(1);
        }

        if(!parseTimeField(ioStartText,&ioStart) || !parseTimeField(ioDurationText,&ioDuration)){
            printf("Invalid I/O details.\n");
            exit(1);
        }

        if(pid<=0 || burst<=0 || (ioDuration>0 && (ioStart<=0 || ioStart>=burst)) || (ioDuration==0 && ioStart!=0) || search(&map,pid)!=NULL){
            printf("Invalid or duplicate process details.\n");
            exit(1);
        }

        PCB *p=&processes[n];

        strcpy(p->name,first);

        p->pid=pid;
        p->burst=burst;
        p->io_start=ioStart;
        p->io_duration=ioDuration;

        p->state=READY;
        p->executed=0;
        p->io_used=0;
        p->io_done=(ioDuration==0);
        p->io_end_time=-1;
        p->io_begin_time=-1;
        p->turnaround=0;
        p->completion=0;
        p->waiting=0;
        p->killed=0;

        insert(&map,p);
        enqueue(&ready,p);
        n++;
    }

    if(n==0){
        printf("No process details provided.\n");
        exit(1);
    }

    for(int i=0;i<k;i++){
        if(search(&map,events[i].pid)==NULL){
            printf("KILL event contains an invalid PID.\n");
            exit(1);
        }
    }
}

void handleKills(int time,PCB **running,int *active){
    for(int i=0;i<k;i++){
        if(events[i].processed || events[i].time>time){
            continue;
        }

        events[i].processed=1;
        PCB *p=search(&map,events[i].pid);
        if(p==NULL || p->state==TERMINATED){
            continue;
        }
        if(p->state==READY){
            removeProcess(&ready,p->pid);
        }
        else if(p->state==WAITING){
            removeProcess(&waiting,p->pid);
        }
        else if(p->state==RUNNING){
            *running=NULL;
        }
        terminateProcess(p,time,1);
        (*active)--;
    }
}

void completeIO(int time){
    QueueNode *current=waiting.front;
    QueueNode *prev=NULL;
    while(current!=NULL){
        QueueNode *next=current->next;
        PCB *p=current->process;

        if(p->io_end_time<=time){
            if(prev==NULL){
                waiting.front=next;
            }else{
                prev->next=next;
            }

            if(current==waiting.rear){
                waiting.rear=prev;
            }
            free(current);
            p->io_done=1;
            p->io_used=p->io_duration;
            p->state=READY;

            enqueue(&ready,p);
            printf("[TIME %d] PID %d (%s) I/O COMPLETED\n",time,p->pid,p->name);
        }
        else{
            prev=current;
        }
        current=next;
    }
}

void simulateFCFS(){
    int time=0;
    int active=n;

    PCB *running=NULL;
    printf("\n========== SIMULATION STARTED ==========\n");
    while(active>0){
        handleKills(time,&running,&active);
        completeIO(time);
        if(running==NULL){
            running=dequeue(&ready);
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
                terminateProcess(p,time+1,0);
                active--;
            }
            else if(!p->io_done && p->io_duration>0 && p->executed==p->io_start){
                running=NULL;
                p->state=WAITING;
                p->io_begin_time=time+1;
                p->io_end_time=p->io_begin_time+p->io_duration;

                enqueue(&waiting,p);
                printf("[TIME %d] PID %d (%s) I/O REQUEST\n",time+1,p->pid,p->name);
            }
        }
        else{
            printf("[TIME %d] CPU IDLE\n",time);
        }
        time++;
    }
    printf("\n========== SIMULATION COMPLETED ==========\n");
}

void display(){
    int hasKilled=0;
    for(int i=0;i<n;i++){
        if(processes[i].killed){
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

    for(int i=0;i<n;i++){
        PCB *p=&processes[i];
        if(p->killed){
            char status[30];
            snprintf(status,sizeof(status),"KILLED at %d",p->completion);
            printf("%-8d %-15s %-8d %-8d %-15s %-12s %-10s\n",p->pid,p->name,p->burst,p->io_duration,status,"-","-");
        }
        else{
            p->turnaround=p->completion;
            p->waiting=p->turnaround-p->burst;
            if(hasKilled){
                printf("%-8d %-15s %-8d %-8d %-15s %-12d %-10d\n",p->pid,p->name,p->burst,p->io_duration,"OK",p->turnaround,p->waiting);
            }
            else{
                printf("%-8d %-15s %-8d %-8d %-12d %-10d\n",p->pid,p->name,p->burst,p->io_duration,p->turnaround,p->waiting);
            }
        }
    }
    printf("\n=========================================\n");
}

int main(){
    initQueue(&ready);
    initQueue(&waiting);
    initQueue(&terminated);

    inputProcesses();

    simulateFCFS();

    display();

    clearQueue(&ready);
    clearQueue(&waiting);
    clearQueue(&terminated);

    free(map.table);
    free(processes);
    free(events);

    return 0;
}