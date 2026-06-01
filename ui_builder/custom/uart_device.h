/*
 * Copyright (C) 2025, ArtInChip Technology Co., Ltd
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Authors:  Ning Fang <ning.fang@artinchip.com>
 */

#ifndef UART_DEVICE_H
#define UART_DEVICE_H

typedef struct {
    rt_device_t dev;
} uart_dev_t;

#ifdef __RTTHREAD__
#include "stdlib.h"
#include "string.h"
#include <rtthread.h>
#include <aic_core.h>
#include "uart_msg_queue.h"

#define MAX_MSG_NUM 256
#define WAIT_TIMEOUT_MS 1000



uart_dev_t *uart_device_create(char *uart, int boaud, int data_bits, int stop_bits, int parity);

int uart_device_send(uart_dev_t *device, unsigned char *data, int len);

int uart_device_start_receive_thread(uart_dev_t *device, int priority);
#endif //__RTTHREAD__

#endif // UART_DEVICE_H
