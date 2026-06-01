/*
 * Copyright (C) 2025 ArtInChip Technology Co., Ltd.
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 */

#ifdef __RTTHREAD__
#include "uart_msg_queue.h"

uart_msg_queue_t *uart_msg_queue_create(int msg_num)
{
    uart_msg_queue_t *queue;

    queue = (uart_msg_queue_t *)malloc(sizeof(uart_msg_queue_t));
    if (!queue) {
        printf("malloc uart_rx_msg_queue_t failed!\n");
        return NULL;
    }

    memset(queue, 0, sizeof(uart_msg_queue_t));
    queue->msg_queue = rt_mq_create("uart_rx_mq", sizeof(uart_msg_t), msg_num, RT_IPC_FLAG_FIFO);
    if (!queue->msg_queue) {
        printf("create message queue failed!\n");
        goto EXIT;
    }

    return queue;
EXIT:
    if (queue) {
        if (queue->msg_queue)
            rt_mq_delete(queue->msg_queue);

        free(queue);
    }

    return NULL;
}

void uart_msg_queue_destory(uart_msg_queue_t *queue)
{
    if (queue) {
        if (queue->msg_queue)
            rt_mq_delete(queue->msg_queue);

        free(queue);
    }

    return;
}

int uart_msg_queue_send(uart_msg_queue_t *queue, uart_msg_t *msg)
{
    if (!queue)
        return -1;

    if(rt_mq_send(queue->msg_queue, msg, sizeof(uart_msg_t)) == RT_EOK)
        return 0;

    return -1;
}

int uart_msg_queue_recv(uart_msg_queue_t *queue, uart_msg_t *msg, int timeout_ms)
{
    if (!queue)
        return -1;

    if(rt_mq_recv(queue->msg_queue, msg, sizeof(uart_msg_t), (rt_int32_t)timeout_ms) == RT_EOK) {
        return 0;
    }

    return -1;
}
#endif
