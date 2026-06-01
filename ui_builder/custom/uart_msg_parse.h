/*
 * Copyright (C) 2025 ArtInChip Technology Co., Ltd.
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 */

#ifndef UART_MSG_PARSE_H
#define UART_MSG_PARSE_H

#include "stdlib.h"
#include "string.h"

#define UART_FRAME_HEAD 0xCA
#define UART_FRAME_END  0xCB

#define SUM_CHECK_EN 1

typedef void (*parse_msg_cb)(unsigned char *, int);

typedef enum {
    UART_RX_HEAD_STATUS,
    UART_RX_LENGTH_STATUS,
    UART_RX_DATA_STATUS,
    UART_RX_CRC_STATUS,
    UART_RX_END_STATUS,
} uart_status_t;

typedef struct {
    uart_status_t status;
    int func;
    int cur_index;
    unsigned char length;
    unsigned char data[256];
    unsigned char crc;
    parse_msg_cb msg_cb;
} uart_rx_parse_t;

int uart_rx_parse_init(uart_rx_parse_t *cmd);

int uart_rx_parse_set_cb(uart_rx_parse_t *cmd, parse_msg_cb msg_cb);

int uart_rx_parse_init(uart_rx_parse_t *cmd);

int uart_rx_parse_frame(uart_rx_parse_t *cmd,  unsigned char *data, int size);

#endif // UART_MSG_PARSE_H
