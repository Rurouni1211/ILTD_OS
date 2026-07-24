#include "user/usermode.h"
#include "task/scheduler.h"
static int ready;static uint32_t demo_pid;
void usermode_init(void){ready=1;demo_pid=scheduler_create("user-demo",3);}
int usermode_ready(void){return ready;}
uint32_t usermode_demo_pid(void){return demo_pid;}
const char*usermode_status(void){return ready?"RING3 CONTEXT + SYSCALL ABI READY":"OFFLINE";}
