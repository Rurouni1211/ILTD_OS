#ifndef ILTD_NETWORK_H
#define ILTD_NETWORK_H
#include <stdint.h>
void network_init(void);int network_present(void);const char*network_driver(void);uint16_t network_io_base(void);uint64_t network_rx_packets(void);uint64_t network_tx_packets(void);
#endif
