
#include<stdio.h>
#include<stdlib.h>
#include<string.h>
#define BUFFER_SIZE 256
#define CMD_SIZE 50
#define MIN_CAP 1
#define MAX_CAP 1000


struct queue{
    int key;
    char *data;
    struct queue *next;
    struct queue *prev;
};

struct hashmap{
    struct queue *qNodeAdd; //Queue Node Address
    struct hashmap *nextHashEntry; //in same, the nex linked hash
    int key;
};

struct LRUCache{
    int capacity;
    int size;
    struct queue *head; //MRU
    struct queue *tail; //LRU
    struct hashmap **hashMapArray;
    // this points to an array containing many pointers and each pointer is of type 'struct hashmap*'
};

int readLine(char *str){
    int ch;
    if(fgets(str,BUFFER_SIZE,stdin)==NULL){
        return 0; //input taking failed
    }

    if(strchr(str,'\n')==NULL){
        ch=getchar();
        if(ch!='\n' && ch!=EOF){
            //buffer overflow so extra input to be discarded
            while((ch=getchar())!='\n' && ch!=EOF);
            return -1;
        }
    }

    str[strcspn(str,"\n")]='\0';
    return 1;
}

int validateCreateCommand(char *input,int *capacity){
    char extra;
    if(sscanf(input,"createCache %d %c",capacity,&extra)==1){
        if(*capacity>=MIN_CAP && *capacity<=MAX_CAP){
            return 1;
        }
    }
    return 0;
}
int validatePutCommand(char *input,int *key,char *data){
    char extra;
    if(sscanf(input,"put %d %255s %c",key,data,&extra)==2){
        return 1;
    }
    return 0;
}
int validateGetCommand(char *input,int *key){
    char extra;
    if(sscanf(input,"get %d %c",key,&extra)==1){
        return 1;
    }
    return 0;
}
int validateExitCommand(char *command){
    if(strcmp(command,"exit")==0){
        return 1;
    }
    return 0;
}

struct LRUCache *createCache(int capacity){
    struct LRUCache *cache=malloc(sizeof(struct LRUCache));
    if(cache==NULL) return NULL;
    cache->capacity=capacity;
    cache->size=0;
    cache->head=NULL;
    cache->tail=NULL;
    cache->hashMapArray=malloc(capacity*sizeof(struct hashmap *));

    if(cache->hashMapArray==NULL){
        free(cache);
        return NULL;
    }

    for(int i=0;i<capacity;i++){
        cache->hashMapArray[i]=NULL;
    }
    return cache;
}

int hashFunction(int key,int capacity){
    return (unsigned int)key % (unsigned int)capacity;
}

struct queue *createQueueNode(int key,char *data){
    struct queue *newNode=malloc(sizeof(struct queue));
    if(newNode==NULL) return NULL;
    newNode->data=malloc(strlen(data)+1); //+1 for \0

    if(newNode->data==NULL){
        free(newNode);
        return NULL;
    }
    strcpy(newNode->data,data);
    newNode->key=key;
    newNode->next=NULL;
    newNode->prev=NULL;
    return newNode;
}
struct hashmap *createHashNode(int key,struct queue *queueNode){
    struct hashmap *newNode=malloc(sizeof(struct hashmap));
    if(newNode==NULL){
        return NULL;
    }
    newNode->key=key;
    newNode->qNodeAdd=queueNode;
    newNode->nextHashEntry=NULL;
    return newNode;
}


struct hashmap *searchHashMap(struct LRUCache *cache,int key){
    int idx=hashFunction(key,cache->capacity);
    struct hashmap *curr=cache->hashMapArray[idx];
    while(curr!=NULL){
        if(curr->key==key){
            return curr;
        }
        curr=curr->nextHashEntry;
    }
    return NULL;
}

int updateNodeData(struct queue *node,char *data){
    char *newData=malloc(strlen(data)+1);
    if(newData==NULL) return 0;
    strcpy(newData,data);
    free(node->data);
    node->data=newData;
    return 1;
}

void moveToHead(struct LRUCache *cache,struct queue *node){
    if(cache->head==node) return; //if already it was MRU then return
    if(node==cache->tail){
        cache->tail=node->prev; //if it was tail thn make the second last as tail
        cache->tail->next=NULL;
    }
    else{
        node->prev->next=node->next; //skip this current node
        node->next->prev=node->prev;
    }
    node->prev=NULL; //bcoz at head there is no prev
    node->next=cache->head;
    cache->head->prev=node;
    cache->head=node;
}

void insertAtHead(struct LRUCache *cache,struct queue *newNode){
    newNode->prev=NULL;
    newNode->next=cache->head;
    if(cache->head!=NULL){
        //if cache not empty
        cache->head->prev=newNode;
    }
    else{
        //if Cache is empty then we tail is also this node
        cache->tail=newNode;
    }
    cache->head=newNode;
}

void insertHashNode(struct LRUCache *cache,struct hashmap *newNode){
    int index=hashFunction(newNode->key,cache->capacity);
    //Make the new node point to the first node currently present at this index
    newNode->nextHashEntry=cache->hashMapArray[index];
     //Update this index to point to the new node
    cache->hashMapArray[index]=newNode;
}

struct queue *removeTail(struct LRUCache *cache){
    if(cache->tail==NULL) return NULL; //no node is there then return
    struct queue *temp=cache->tail;
    if(cache->head==cache->tail){
        cache->head=NULL; //if single node then head tail same
        cache->tail=NULL;
    }
    else{
        cache->tail=cache->tail->prev;   //in DLL queue
        cache->tail->next=NULL;
    }
    temp->next=NULL;
    temp->prev=NULL;
    return temp;
}

//this deletes the HashMap node(LRU node) with the matching key when the cache is full
void deleteHashEntry(struct LRUCache *cache,int key){
    //index of the HashMap array where the key will be searched
    int index=hashFunction(key,cache->capacity);
    struct hashmap *curr=cache->hashMapArray[index];//Address of the first HashMap node at this index
    struct hashmap *previous=NULL;//Address of the previous HashMap node
    while(curr!=NULL){
        if(curr->key==key){
            if(previous==NULL){
                //means curr is the first node
                cache->hashMapArray[index]=curr->nextHashEntry;
            }
            else{
                //skip curr node to del it
                previous->nextHashEntry=curr->nextHashEntry;
            }
            free(curr);
            return;
        }
        else{
            previous=curr;
            curr=curr->nextHashEntry;
        }
    }
}

void deleteLRU(struct LRUCache *cache){
    struct queue *temp=removeTail(cache);
    if(temp==NULL) return; //when no node to remove is there
    deleteHashEntry(cache,temp->key);
    free(temp->data);
    free(temp);
    cache->size--;
}

int put(struct LRUCache *cache,int key,char *data){
    struct hashmap *exist=searchHashMap(cache,key);
    //if key already exists
    if(exist!=NULL){
        //Update existing data
        //exist is the HashMap node address, exist->qNodeAdd is its Queue node address, and data is the new value to update.
        if(!updateNodeData(exist->qNodeAdd,data)){
            return 0;
        }
        //Make existing node MRU
        moveToHead(cache,exist->qNodeAdd);
        return 1;
    }
    //if key not found
    //Create new Queue node
    struct queue *newQueueNode=createQueueNode(key,data);
    if(newQueueNode==NULL) return 0;
    //Create new HashMap node
    struct hashmap *newHashNode=createHashNode(key,newQueueNode);
    if(newHashNode==NULL){
        free(newQueueNode->data);
        free(newQueueNode);
        return 0;
    }
    // Remove LRU (tail) if cache is full
    if(cache->size==cache->capacity){
        deleteLRU(cache);
    }
    //Insert into Queue and HashMap
    insertAtHead(cache,newQueueNode);
    insertHashNode(cache,newHashNode);
    cache->size++;
    return 1;
}

char *get(struct LRUCache *cache,int key){
    struct hashmap *exist=searchHashMap(cache,key);
    if(exist==NULL) return NULL;
    moveToHead(cache,exist->qNodeAdd);
    return exist->qNodeAdd->data;
}

void freeCache(struct LRUCache *cache){
    int i;
    struct queue *currQueue;
    struct queue *nextQueue;
    struct hashmap *currHash;
    struct hashmap *nextHash;

    if(cache==NULL) return;

    //Free all Queue nodes and their data
    currQueue=cache->head;
    while(currQueue!=NULL){
        nextQueue=currQueue->next;
        free(currQueue->data);
        free(currQueue);
        currQueue=nextQueue;
    }

    //Free all HashMap nodes
    for(i=0;i<cache->capacity;i++){
        currHash=cache->hashMapArray[i];
        while(currHash!=NULL){
            nextHash=currHash->nextHashEntry;
            free(currHash);
            currHash=nextHash;
        }
    }

    //Free HashMap array and Cache structure
    free(cache->hashMapArray);
    free(cache);
}

int main(){
    struct LRUCache *cache=NULL;
    struct LRUCache *newCache;
    char input[BUFFER_SIZE];
    char data[BUFFER_SIZE];
    char command[CMD_SIZE];

    int capacity;
    int key;
    int status;

    while(1){

        status=readLine(input);
        if(status==0){
            break;
        }
        if(status==-1){
            printf("Input line too long\n");
            continue;
        }

        if(sscanf(input,"%49s",command)!=1){
            continue;
        }

        if(strcmp(command,"createCache")==0){
            if(validateCreateCommand(input,&capacity)){
                newCache=createCache(capacity);
                if(newCache!=NULL){
                    freeCache(cache);
                    cache=newCache;
                }
                else{
                    printf("Memory allocation failed.\n");
                }
            }
            else{
                printf("Invalid createCache command\n");
            }
        }

        else if(strcmp(command,"put")==0){
            if(validatePutCommand(input,&key,data)){
                if(cache!=NULL){
                    put(cache,key,data);
                }
                else{
                    printf("Create cache first\n");
                }
            }
            else{
                printf("Invalid put command\n");
            }
        }

        else if(strcmp(command,"get")==0){
            if(validateGetCommand(input,&key)){
                if(cache!=NULL){
                    char *result=get(cache,key);
                    if(result!=NULL){
                        printf("%s\n",result);
                    }
                    else{
                        printf("NULL\n");
                    }
                }
                else{
                    printf("Create cache first\n");
                }
            }
            else{
                printf("Invalid get command\n");
            }
        }

        else if(strcmp(command,"exit")==0){
            if(validateExitCommand(command)){
                break;
            }
        }

        else{
            printf("Invalid command\n");
        }
    }

    freeCache(cache);
    return 0;
}