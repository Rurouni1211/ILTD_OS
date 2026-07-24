#include "net/network.h"
#include "pci/pci.h"
static int present;static uint16_t io_base;static const char*driver="NONE";static uint64_t rx,tx;
void network_init(void){present=0;io_base=0;driver="NONE";for(uint16_t i=0;i<pci_device_count();i++){const pci_device_t*d=pci_device_at(i);if(d&&d->vendor==0x10EC&&d->device==0x8139){present=1;driver="RTL8139";io_base=(uint16_t)(d->bar0&0xFFFC);break;}}}
int network_present(void){return present;}const char*network_driver(void){return driver;}uint16_t network_io_base(void){return io_base;}uint64_t network_rx_packets(void){return rx;}uint64_t network_tx_packets(void){return tx;}
