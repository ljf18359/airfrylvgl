/*
 * Copyright (C) 2025 ArtInChip Technology Co., Ltd.
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 */

#ifndef UART_MSG_QUEUE_H
#define UART_MSG_QUEUE_H

#ifdef __RTTHREAD__
#include "stdlib.h"
#include "string.h"
#include <aic_core.h>
#include <rtthread.h>

typedef struct {
    int msg_len;
} uart_msg_t;

typedef struct {
    struct rt_messagequeue *msg_queue;
    int msg_num;
} uart_msg_queue_t;

uart_msg_queue_t *uart_msg_queue_create(int msg_num);

void uart_msg_queue_destory(uart_msg_queue_t *queue);

int uart_msg_queue_send(uart_msg_queue_t *queue, uart_msg_t *msg);

int uart_msg_queue_recv(uart_msg_queue_t *queue, uart_msg_t *msg, int timeout_ms);

#endif

#endif // UART_MSG_QUEUE_H
