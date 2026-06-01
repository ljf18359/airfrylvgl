/*
 * Copyright (C) 2025 ArtInChip Technology Co., Ltd.
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 */

#include "uart_msg_parse.h"
#include "custom.h"

int uart_rx_parse_init(uart_rx_parse_t *cmd)
{
    cmd->status = UART_RX_HEAD_STATUS;
    cmd->cur_index = 0;
    cmd->func = 0;
    cmd->crc = 0;
    cmd->msg_cb = NULL;

    return 0;
}

int uart_rx_parse_set_cb(uart_rx_parse_t *cmd, parse_msg_cb msg_cb)
{
    cmd->msg_cb = msg_cb;
    return 0;
}

int uart_rx_parse_frame(uart_rx_parse_t *cmd,  unsigned char *data, int size)
{
    while(size > 0) {
        switch(cmd->status) {
            
        case UART_RX_HEAD_STATUS:
            if (data[0] == UART_FRAME_HEAD) {
                cmd->status = UART_RX_LENGTH_STATUS;
 //               app_logd("step1: frame header:%02x\n", data[0]);
                printf("step1: frame header:%02x\n", data[0]);
            }
            data++;
            size--;
            break;

        case UART_RX_LENGTH_STATUS:
            cmd->length = data[0];
            cmd->cur_index = 0;
            cmd->status = UART_RX_DATA_STATUS;
//            app_logd("step2: frame length:%02x\n", data[0]);
            data++;
            size--;
            break;

        case UART_RX_DATA_STATUS:
            if (cmd->length - cmd->cur_index <= size) {
                int cur_size = cmd->length - cmd->cur_index;
                app_logd("step3: frame data:%02x\n", data[0]);
                memcpy(&cmd->data[cmd->cur_index], data, cur_size);
                data += cur_size;
                size -= cur_size;
                cmd->cur_index = cmd->length;
                cmd->status = UART_RX_CRC_STATUS;
            } else {
                memcpy(&cmd->data[cmd->cur_index], data, size);
                data += size;
                cmd->cur_index += size;
                size = 0;
            }
            break;

        case UART_RX_CRC_STATUS:
            cmd->crc = 0;
            cmd->crc += UART_FRAME_HEAD;
            cmd->crc += cmd->length;

            for (int i = 0; i < cmd->length; i++) {
                cmd->crc += cmd->data[i];
            }

            if (data[0] == cmd->crc) {
                app_logd("step4: frame crc:%02x\n", data[0]);
                cmd->status = UART_RX_END_STATUS;
            } else {
#if SUM_CHECK_EN
                cmd->status = UART_RX_HEAD_STATUS;
                printf("error: cmd->crc:%02x %02x\n", cmd->crc, data[0]);
#else
                app_logd("step4: frame unchecked crc:%02x\n", data[0]);
                cmd->status = UART_RX_END_STATUS;
#endif
            }

            data++;
            size--;
            break;

        case UART_RX_END_STATUS:
            if (data[0] == UART_FRAME_END) {
                // process msg callback;
                if (cmd->msg_cb)
                    cmd->msg_cb(cmd->data, cmd->length);

                app_logd("step5: frame end:%02x\n", data[0]);
            } else {
                printf("step5: frame end:%02x %02x\n", data[0], UART_RX_END_STATUS);
            }
            cmd->status = UART_RX_HEAD_STATUS;
            data++;
            size--;
            break;

        default:
            printf("defaut error:%02x\n", data[0]);
            cmd->status = UART_RX_HEAD_STATUS;
            data++;
            size--;
            break;
        }
    }

    return 0;
}
