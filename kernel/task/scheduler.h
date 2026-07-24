#ifndef ILTD_SCHEDULER_H
#define ILTD_SCHEDULER_H
#include <stdint.h>
#include <stddef.h>
#define SCHED_MAX_TASKS 16
typedef enum { TASK_UNUSED=0, TASK_READY, TASK_RUNNING, TASK_SLEEPING, TASK_STOPPED } task_state_t;
typedef struct { uint32_t pid; char name[24]; task_state_t state; uint64_t created_tick; uint64_t wake_tick; uint64_t runtime_ticks; uint8_t privilege; } task_info_t;
void scheduler_init(void);
uint32_t scheduler_create(const char *name, uint8_t privilege);
void scheduler_tick(uint64_t now);
size_t scheduler_snapshot(task_info_t *out, size_t capacity);
int scheduler_kill(uint32_t pid);
int scheduler_sleep(uint32_t pid, uint64_t ticks);
const char *scheduler_state_name(task_state_t state);
uint32_t scheduler_current_pid(void);
#endif
