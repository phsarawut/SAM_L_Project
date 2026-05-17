#ifndef HOST_COMM_H
#define HOST_COMM_H

#include <stdint.h>

void host_comm_task(void);
void send_ack(uint8_t command, uint8_t status);
void protocol_process_byte(uint8_t data);
void protocol_handle_frame(uint8_t command, uint8_t *payload, uint16_t length);
uint32_t host_comm_rx_byte_count(void);
uint32_t host_comm_rx_frame_count(void);
uint8_t host_comm_debug_last_command(void);
uint8_t host_comm_debug_last_checksum_expected(void);
uint8_t host_comm_debug_last_checksum_received(void);

#endif
