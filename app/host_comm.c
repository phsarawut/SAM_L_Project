#include "host_comm.h"

#include <stdint.h>
#include <stdio.h>

#include "../bsp/gpio.h"
#include "../bsp/uart.h"
#include "../bsp/usb_cdc.h"
#include "../config/board_config.h"
#include "../system/rtc_clock.h"
#include "display_app.h"

#define HOST_COMM_SOF1 0xA5u
#define HOST_COMM_SOF2 0x5Au
#define HOST_COMM_MAX_PAYLOAD 256u

#define HOST_CMD_SET_TIME 0x01u
#define HOST_CMD_BG_BEGIN 0x10u
#define HOST_CMD_BG_DATA  0x11u
#define HOST_CMD_BG_END   0x12u
#define HOST_CMD_SET_CLOCK_COLOR 0x20u
#define HOST_CMD_PING     0x7Fu

#define HOST_STATUS_OK          0x00u
#define HOST_STATUS_BAD_LENGTH  0x01u
#define HOST_STATUS_NOT_READY   0x02u
#define HOST_STATUS_BAD_ARG     0x03u

typedef enum {
    PARSER_SOF1,
    PARSER_SOF2,
    PARSER_CMD,
    PARSER_LEN_LO,
    PARSER_LEN_HI,
    PARSER_PAYLOAD,
    PARSER_CHECKSUM
} parser_state_t;

static parser_state_t parser_state;
static uint8_t parser_cmd;
static uint16_t parser_length;
static uint16_t parser_index;
static uint8_t parser_checksum;
static uint8_t parser_payload[HOST_COMM_MAX_PAYLOAD];
static uint8_t protocol_background_active;
static volatile uint32_t rx_byte_count;
static volatile uint32_t rx_frame_count;
volatile uint8_t host_comm_debug_rx_bytes[16];
volatile uint8_t host_comm_debug_rx_index;
static volatile uint8_t debug_last_command;
static volatile uint8_t debug_last_checksum_expected;
static volatile uint8_t debug_last_checksum_received;

static void host_send_frame(uint8_t command, const uint8_t *payload, uint16_t length)
{
    static uint8_t frame[5u + HOST_COMM_MAX_PAYLOAD + 1u];
    uint8_t checksum;
    uint16_t i;

    if (length > HOST_COMM_MAX_PAYLOAD) {
        return;
    }

    frame[0] = HOST_COMM_SOF1;
    frame[1] = HOST_COMM_SOF2;
    frame[2] = command;
    frame[3] = (uint8_t)length;
    frame[4] = (uint8_t)(length >> 8u);

    checksum = (uint8_t)(command + (uint8_t)length + (uint8_t)(length >> 8u));
    for (i = 0u; i < length; i++) {
        checksum = (uint8_t)(checksum + payload[i]);
        frame[5u + i] = payload[i];
    }
    frame[5u + length] = checksum;

    usb_cdc_write(frame, (uint16_t)(6u + length));
}

static void send_ack(uint8_t command, uint8_t status)
{
    uint8_t payload = status;

    host_send_frame((uint8_t)(command | 0x80u), &payload, 1u);
}

static void handle_set_time(const uint8_t *payload, uint16_t length)
{
    rtc_time_t time;
    char buf[80];
    int  len;

    if (length != 6u) {
        send_ack(HOST_CMD_SET_TIME, HOST_STATUS_BAD_LENGTH);
        return;
    }

    time.year   = payload[0];
    time.month  = payload[1];
    time.day    = payload[2];
    time.hour   = payload[3];
    time.minute = payload[4];
    time.second = payload[5];

    /* Reject implausible or out-of-range values before touching the RTC.
     * year < RTC_YEAR_MIN catches host encoding bugs such as sending the
     * raw calendar year (2026) or a wrong epoch offset (year=5 for 2005)
     * instead of the expected offset-from-2000 value (26 for 2026). */
    if ((time.year < RTC_YEAR_MIN) || (time.year > 99u) ||
        (time.month < 1u)  || (time.month > 12u) ||
        (time.day < 1u)    || (time.day > 31u)   ||
        (time.hour > 23u)  || (time.minute > 59u) || (time.second > 59u)) {
        len = snprintf(buf, sizeof(buf),
                       "[rtc] SET_TIME REJECT: yr=%u mo=%u dy=%u %02u:%02u:%02u\r\n",
                       (unsigned)time.year,   (unsigned)time.month,
                       (unsigned)time.day,    (unsigned)time.hour,
                       (unsigned)time.minute, (unsigned)time.second);
        if (len > 0) {
            uart3_write((const uint8_t *)buf, (uint16_t)len);
        }
        send_ack(HOST_CMD_SET_TIME, HOST_STATUS_BAD_ARG);
        return;
    }

    len = snprintf(buf, sizeof(buf),
                   "[rtc] SET_TIME: 20%02u-%02u-%02u %02u:%02u:%02u\r\n",
                   (unsigned)time.year,   (unsigned)time.month,
                   (unsigned)time.day,    (unsigned)time.hour,
                   (unsigned)time.minute, (unsigned)time.second);
    if (len > 0) {
        uart3_write((const uint8_t *)buf, (uint16_t)len);
    }

    rtc_clock_set_time(&time);
    send_ack(HOST_CMD_SET_TIME, HOST_STATUS_OK);
}

static void handle_background_begin(const uint8_t *payload, uint16_t length)
{
    uint16_t width;
    uint16_t height;

    if (length != 4u) {
        send_ack(HOST_CMD_BG_BEGIN, HOST_STATUS_BAD_LENGTH);
        return;
    }
    if (!display_app_ready()) {
        send_ack(HOST_CMD_BG_BEGIN, HOST_STATUS_NOT_READY);
        return;
    }

    width = (uint16_t)payload[0] | ((uint16_t)payload[1] << 8u);
    height = (uint16_t)payload[2] | ((uint16_t)payload[3] << 8u);

    if (display_app_background_begin(width, height)) {
        protocol_background_active = 1u;
        send_ack(HOST_CMD_BG_BEGIN, HOST_STATUS_OK);
    } else {
        protocol_background_active = 0u;
        send_ack(HOST_CMD_BG_BEGIN, HOST_STATUS_BAD_ARG);
    }
}

static void handle_background_data(const uint8_t *payload, uint16_t length)
{
    if (protocol_background_active == 0u) {
        send_ack(HOST_CMD_BG_DATA, HOST_STATUS_NOT_READY);
        return;
    }
    if ((length == 0u) || ((length & 1u) != 0u)) {
        send_ack(HOST_CMD_BG_DATA, HOST_STATUS_BAD_LENGTH);
        return;
    }

    send_ack(
        HOST_CMD_BG_DATA,
        display_app_background_write(payload, length) ? HOST_STATUS_OK : HOST_STATUS_BAD_ARG);
}

static void handle_background_end(uint16_t length)
{
    if (length != 0u) {
        send_ack(HOST_CMD_BG_END, HOST_STATUS_BAD_LENGTH);
        return;
    }
    if (protocol_background_active == 0u) {
        send_ack(HOST_CMD_BG_END, HOST_STATUS_NOT_READY);
        return;
    }

    if (display_app_background_end()) {
        protocol_background_active = 0u;
        send_ack(HOST_CMD_BG_END, HOST_STATUS_OK);
    } else {
        protocol_background_active = 0u;
        send_ack(HOST_CMD_BG_END, HOST_STATUS_BAD_ARG);
    }
}

static void handle_set_clock_color(const uint8_t *payload, uint16_t length)
{
    uint16_t color;

    if (length != 2u) {
        send_ack(HOST_CMD_SET_CLOCK_COLOR, HOST_STATUS_BAD_LENGTH);
        return;
    }

    color = ((uint16_t)payload[0] << 8u) | payload[1];
    display_app_set_clock_color(color);
    send_ack(HOST_CMD_SET_CLOCK_COLOR, HOST_STATUS_OK);
}

void protocol_handle_frame(uint8_t command, uint8_t *payload, uint16_t length)
{
    rx_frame_count++;
    debug_last_command = command;

    switch (command) {
    case HOST_CMD_SET_TIME:
        handle_set_time(payload, length);
        break;
    case HOST_CMD_BG_BEGIN:
        handle_background_begin(payload, length);
        break;
    case HOST_CMD_BG_DATA:
        handle_background_data(payload, length);
        break;
    case HOST_CMD_BG_END:
        handle_background_end(length);
        break;
    case HOST_CMD_SET_CLOCK_COLOR:
        handle_set_clock_color(payload, length);
        break;
    case HOST_CMD_PING:
        send_ack(HOST_CMD_PING, HOST_STATUS_OK);
        break;
    default:
        break;
    }
}

static void parser_reset(void)
{
    parser_state = PARSER_SOF1;
    parser_cmd = 0u;
    parser_length = 0u;
    parser_index = 0u;
    parser_checksum = 0u;
}

void protocol_process_byte(uint8_t data)
{
    rx_byte_count++;
    host_comm_debug_rx_bytes[host_comm_debug_rx_index & 0x0Fu] = data;
    host_comm_debug_rx_index++;
    gpio_toggle(LED0_PORT_GROUP, LED0_MASK);

    switch (parser_state) {
    case PARSER_SOF1:
        if (data == HOST_COMM_SOF1) {
            parser_state = PARSER_SOF2;
        }
        break;
    case PARSER_SOF2:
        parser_state = (data == HOST_COMM_SOF2) ? PARSER_CMD : PARSER_SOF1;
        break;
    case PARSER_CMD:
        parser_cmd = data;
        parser_checksum = data;
        parser_state = PARSER_LEN_LO;
        break;
    case PARSER_LEN_LO:
        parser_length = data;
        parser_checksum = (uint8_t)(parser_checksum + data);
        parser_state = PARSER_LEN_HI;
        break;
    case PARSER_LEN_HI:
        parser_length |= (uint16_t)data << 8u;
        parser_checksum = (uint8_t)(parser_checksum + data);
        if (parser_length > HOST_COMM_MAX_PAYLOAD) {
            parser_reset();
        } else if (parser_length == 0u) {
            parser_state = PARSER_CHECKSUM;
        } else {
            parser_index = 0u;
            parser_state = PARSER_PAYLOAD;
        }
        break;
    case PARSER_PAYLOAD:
        parser_payload[parser_index++] = data;
        parser_checksum = (uint8_t)(parser_checksum + data);
        if (parser_index >= parser_length) {
            parser_state = PARSER_CHECKSUM;
        }
        break;
    case PARSER_CHECKSUM:
        debug_last_checksum_expected = parser_checksum;
        debug_last_checksum_received = data;
        if (data == parser_checksum) {
            protocol_handle_frame(parser_cmd, parser_payload, parser_length);
        }
        parser_reset();
        break;
    default:
        parser_reset();
        break;
    }
}

void host_comm_task(void)
{
    uint8_t data;
    uint16_t budget = 1024u;

    while ((budget-- != 0u) && usb_cdc_read_byte(&data)) {
        protocol_process_byte(data);
    }
}

uint32_t host_comm_rx_byte_count(void)
{
    return rx_byte_count;
}

uint32_t host_comm_rx_frame_count(void)
{
    return rx_frame_count;
}

uint8_t host_comm_debug_last_command(void)
{
    return debug_last_command;
}

uint8_t host_comm_debug_last_checksum_expected(void)
{
    return debug_last_checksum_expected;
}

uint8_t host_comm_debug_last_checksum_received(void)
{
    return debug_last_checksum_received;
}
