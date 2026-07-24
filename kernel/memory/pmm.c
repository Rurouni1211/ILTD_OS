#include "pmm.h"
#include "../debug/serial.h"
#define MAX_MEM (16ull*1024*1024*1024)
#define MAX_PAGES (MAX_MEM/PMM_PAGE_SIZE)
#define BM_BYTES (MAX_PAGES/8)
static uint8_t bm[BM_BYTES];static uint64_t total,freec,next=1;
static void set(uint64_t p){bm[p/8]|=1u<<(p%8);}static void clr(uint64_t p){bm[p/8]&=~(1u<<(p%8));}static int test(uint64_t p){return(bm[p/8]&(1u<<(p%8)))!=0;}
static uint64_t up(uint64_t v){return(v+4095)&~4095ull;}static uint64_t down(uint64_t v){return v&~4095ull;}
void pmm_init(struct limine_memmap_response*m){if(!m){serial_write("PMM: no map\n");return;}for(uint64_t i=0;i<BM_BYTES;i++)bm[i]=0xff;uint64_t high=0;for(uint64_t i=0;i<m->entry_count;i++){struct limine_memmap_entry*e=m->entries[i];if(!e)continue;uint64_t end=e->base+e->length;if(end>high)high=end;if(e->type!=LIMINE_MEMMAP_USABLE)continue;uint64_t s=up(e->base),x=down(end);if(s>=MAX_MEM)continue;if(x>MAX_MEM)x=MAX_MEM;for(uint64_t a=s;a<x;a+=4096){uint64_t p=a/4096;if(test(p)){clr(p);freec++;}}}if(high>MAX_MEM)high=MAX_MEM;total=up(high)/4096;if(total&&!test(0)){set(0);if(freec)freec--;}serial_write("PMM total pages: ");serial_write_u64(total);serial_write(" free: ");serial_write_u64(freec);serial_write("\n");}
uint64_t pmm_alloc_page(void){if(!freec)return 0;for(uint64_t p=next;p<total;p++)if(!test(p)){set(p);freec--;next=p+1;return p*4096;}for(uint64_t p=1;p<next&&p<total;p++)if(!test(p)){set(p);freec--;next=p+1;return p*4096;}return 0;}
void pmm_free_page(uint64_t a){if(a&4095)return;uint64_t p=a/4096;if(!p||p>=total)return;if(test(p)){clr(p);freec++;if(p<next)next=p;}}
uint64_t pmm_total_pages(void){return total;}uint64_t pmm_free_pages(void){return freec;}uint64_t pmm_used_pages(void){return total-freec;}
