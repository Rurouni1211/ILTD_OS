#ifndef ILTD_PCI_H
#define ILTD_PCI_H
#include <stdint.h>
typedef struct{uint8_t bus,slot,function;uint16_t vendor,device;uint8_t class_code,subclass;uint32_t bar0;}pci_device_t;
void pci_init(void);uint16_t pci_device_count(void);const pci_device_t*pci_device_at(uint16_t index);uint32_t pci_read32(uint8_t bus,uint8_t slot,uint8_t func,uint8_t off);void pci_write32(uint8_t bus,uint8_t slot,uint8_t func,uint8_t off,uint32_t value);
#endif
