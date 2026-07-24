#include "task/scheduler.h"
static task_info_t tasks[SCHED_MAX_TASKS]; static uint32_t next_pid=1; static size_t current;
static void copy_name(char*d,const char*s){size_t i=0;while(s&&s[i]&&i<23){d[i]=s[i];i++;}d[i]=0;}
void scheduler_init(void){for(size_t i=0;i<SCHED_MAX_TASKS;i++)tasks[i].state=TASK_UNUSED;current=0;next_pid=1;(void)scheduler_create("kernel-idle",0);tasks[0].state=TASK_RUNNING;}
uint32_t scheduler_create(const char*n,uint8_t p){for(size_t i=0;i<SCHED_MAX_TASKS;i++)if(tasks[i].state==TASK_UNUSED){tasks[i].pid=next_pid++;copy_name(tasks[i].name,n);tasks[i].state=TASK_READY;tasks[i].created_tick=0;tasks[i].wake_tick=0;tasks[i].runtime_ticks=0;tasks[i].privilege=p;return tasks[i].pid;}return 0;}
void scheduler_tick(uint64_t now){for(size_t i=0;i<SCHED_MAX_TASKS;i++)if(tasks[i].state==TASK_SLEEPING&&now>=tasks[i].wake_tick)tasks[i].state=TASK_READY;if(tasks[current].state==TASK_RUNNING){tasks[current].runtime_ticks++;tasks[current].state=TASK_READY;}for(size_t n=1;n<=SCHED_MAX_TASKS;n++){size_t i=(current+n)%SCHED_MAX_TASKS;if(tasks[i].state==TASK_READY){current=i;tasks[i].state=TASK_RUNNING;return;}}if(tasks[0].state!=TASK_STOPPED){current=0;tasks[0].state=TASK_RUNNING;}}
size_t scheduler_snapshot(task_info_t*out,size_t cap){size_t n=0;for(size_t i=0;i<SCHED_MAX_TASKS&&n<cap;i++)if(tasks[i].state!=TASK_UNUSED)out[n++]=tasks[i];return n;}
int scheduler_kill(uint32_t pid){for(size_t i=0;i<SCHED_MAX_TASKS;i++)if(tasks[i].pid==pid&&pid!=1){tasks[i].state=TASK_STOPPED;return 1;}return 0;}
int scheduler_sleep(uint32_t pid,uint64_t t){for(size_t i=0;i<SCHED_MAX_TASKS;i++)if(tasks[i].pid==pid&&tasks[i].state!=TASK_STOPPED){tasks[i].wake_tick=t;tasks[i].state=TASK_SLEEPING;return 1;}return 0;}
const char*scheduler_state_name(task_state_t s){switch(s){case TASK_READY:return"READY";case TASK_RUNNING:return"RUN";case TASK_SLEEPING:return"SLEEP";case TASK_STOPPED:return"STOP";default:return"UNUSED";}}
uint32_t scheduler_current_pid(void){return tasks[current].pid;}
