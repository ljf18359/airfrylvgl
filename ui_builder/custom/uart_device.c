/*
 * Copyright (C) 2025 ArtInChip Technology Co., Ltd.
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 */

#ifdef __RTTHREAD__

#include "stdlib.h"
#include "string.h"
#include <rtthread.h>
#include <aic_core.h>
#include "uart_device.h"
#include "uart_msg_parse.h"
#include "uart_msg_queue.h"
#include "custom.h"

static uart_msg_queue_t *mst_queue = NULL;

static void uart_rx_thread_entry(void *parameter)
{
    uart_dev_t *device = (uart_dev_t *)parameter;
    unsigned char data[MAX_MSG_NUM];
    uart_msg_t rx_msg;
    uart_rx_parse_t parse;
    int ret;
    int cur_len;

    uart_rx_parse_init(&parse);
    uart_rx_parse_set_cb(&parse, serial_msg_cb);

    while (1) {
        rt_memset(&rx_msg, 0, sizeof(uart_msg_t));

        ret =  uart_msg_queue_recv(mst_queue, &rx_msg, WAIT_TIMEOUT_MS);
        if (ret == 0) {
            while (rx_msg.msg_len > 0) {
                cur_len = rt_device_read(device->dev, 0, data, rx_msg.msg_len);
                // parse uart cmd
                uart_rx_parse_frame(&parse, data, cur_len);
                rx_msg.msg_len -= cur_len;
            }
        }
    }

    return;
}

static rt_err_t serial_input_cb(rt_device_t dev, rt_size_t size)
{
    uart_msg_t rx_msg;
    int ret;

    rx_msg.msg_len = size;

    ret = uart_msg_queue_send(mst_queue, &rx_msg);
    if (ret < 0) {
        printf("uart msg is full\n");
        return RT_ERROR;
    }

    return RT_EOK;
}

int uart_device_start_receive_thread(uart_dev_t *device, int priority)
{
    rt_thread_t thread = rt_thread_create("ui_msg_send", uart_rx_thread_entry, device, 1024 * 4, priority, 10);
    if (thread == RT_NULL) {
        printf("uart_device_start_rt_thread failed!\n");
        return -1;
    }

    rt_thread_startup(thread);
    return 0;
}

uart_dev_t *uart_device_create(char *uart, int boaud, int data_bits, int stop_bits, int parity)
{
    uart_dev_t *device = NULL;

    // 先创建队列
    mst_queue = uart_msg_queue_create(MAX_MSG_NUM);
    if (!mst_queue) goto EXIT;

    // 分配结构体内存
    device = (uart_dev_t *)malloc(sizeof(uart_dev_t));
    if (!device) goto EXIT;
    memset(device, 0, sizeof(uart_dev_t));

    // 查找设备
    device->dev = rt_device_find(uart);
    if (!device->dev) goto EXIT;
    
    rt_err_t ret = rt_device_open(device->dev, RT_DEVICE_OFLAG_RDWR | RT_DEVICE_FLAG_INT_RX);
    if (ret != RT_EOK) {
        printf("open %s failed!\n", uart);
        goto EXIT;
    }

    // 不做任何 rt_device_control！
    // 不设置波特率！不修改参数！

    // 设置接收回调
    rt_device_set_rx_indicate(device->dev, serial_input_cb);

    printf("uart %s 初始化成功！\n", uart);
    return device;

EXIT:
    if (device) free(device);
    return NULL;
}

int uart_device_send(uart_dev_t *device, unsigned char *data, int len)
{
    rt_size_t ret = rt_device_write(device->dev, 0, data, len);
    
    if (ret < len) {
        printf("Failed to write to serial%u\n",ret);
    } else {
        return 0;
    }

    return -1;
}

#endif //__RTTHREAD__
