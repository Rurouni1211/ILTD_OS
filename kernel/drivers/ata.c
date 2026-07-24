#include "drivers/ata.h"
#include "arch/x86_64/io.h"
#include "debug/serial.h"
#include <stddef.h>
#include <stdint.h>
#define ATA_DATA 0x1F0
#define ATA_ERROR 0x1F1
#define ATA_COUNT 0x1F2
#define ATA_LBA0 0x1F3
#define ATA_LBA1 0x1F4
#define ATA_LBA2 0x1F5
#define ATA_DRIVE 0x1F6
#define ATA_STATUS 0x1F7
#define ATA_COMMAND 0x1F7
#define ATA_ALT_STATUS 0x3F6
#define ATA_CMD_READ 0x20
#define ATA_CMD_WRITE 0x30
#define ATA_CMD_FLUSH 0xE7
#define ATA_CMD_IDENTIFY 0xEC
#define ATA_SR_ERR 0x01
#define ATA_SR_DRQ 0x08
#define ATA_SR_DF 0x20
#define ATA_SR_BSY 0x80
static int detected;
static uint32_t sectors;
static void delay400(void){(void)inb(ATA_ALT_STATUS);(void)inb(ATA_ALT_STATUS);(void)inb(ATA_ALT_STATUS);(void)inb(ATA_ALT_STATUS);}
static int wait_ready(int need_drq){for(uint32_t i=0;i<1000000U;i++){uint8_t s=inb(ATA_STATUS);if(s==0)return 0;if(s&(ATA_SR_ERR|ATA_SR_DF))return 0;if(!(s&ATA_SR_BSY)){if(!need_drq||(s&ATA_SR_DRQ))return 1;}}return 0;}
static void select_lba(uint32_t lba){outb(ATA_DRIVE,(uint8_t)(0xE0U|((lba>>24)&0x0FU)));delay400();}
int ata_init(void){uint16_t id[256];detected=0;sectors=0;outb(ATA_DRIVE,0xA0);delay400();outb(ATA_COUNT,0);outb(ATA_LBA0,0);outb(ATA_LBA1,0);outb(ATA_LBA2,0);outb(ATA_COMMAND,ATA_CMD_IDENTIFY);uint8_t status=inb(ATA_STATUS);if(status==0){serial_write("[WARN] ATA primary master not present\n");return 0;}if(!wait_ready(1)){serial_write("[WARN] ATA IDENTIFY failed\n");return 0;}for(size_t i=0;i<256;i++)id[i]=inw(ATA_DATA);sectors=((uint32_t)id[61]<<16)|id[60];if(sectors==0){serial_write("[WARN] ATA disk reports zero sectors\n");return 0;}detected=1;serial_write("[OK] ATA PIO disk detected, sectors: ");serial_write_u64(sectors);serial_write("\n");return 1;}
int ata_present(void){return detected;}
uint32_t ata_sector_count(void){return sectors;}
int ata_read_sector(uint32_t lba,void *buffer){if(!detected||buffer==NULL||lba>=sectors)return 0;select_lba(lba);outb(ATA_COUNT,1);outb(ATA_LBA0,(uint8_t)lba);outb(ATA_LBA1,(uint8_t)(lba>>8));outb(ATA_LBA2,(uint8_t)(lba>>16));outb(ATA_COMMAND,ATA_CMD_READ);if(!wait_ready(1))return 0;uint16_t *dst=buffer;for(size_t i=0;i<256;i++)dst[i]=inw(ATA_DATA);delay400();return 1;}
int ata_write_sector(uint32_t lba,const void *buffer){if(!detected||buffer==NULL||lba>=sectors)return 0;select_lba(lba);outb(ATA_COUNT,1);outb(ATA_LBA0,(uint8_t)lba);outb(ATA_LBA1,(uint8_t)(lba>>8));outb(ATA_LBA2,(uint8_t)(lba>>16));outb(ATA_COMMAND,ATA_CMD_WRITE);if(!wait_ready(1))return 0;const uint16_t *src=buffer;for(size_t i=0;i<256;i++)outw(ATA_DATA,src[i]);outb(ATA_COMMAND,ATA_CMD_FLUSH);return wait_ready(0);}
