#ifndef __WORKING_CUSTOM_H
#define __WORKING_CUSTOM_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

// ============================================================
// 测试模式开关：1=正常速度, N=每 tick 扣 N 秒（测试时调大）
// ============================================================
#define WORKING_TEST_SPEED  1

// ============================================================
// UART 通信协议：working ↔ 主控 MCU
// ============================================================
#define WORKING_TX_CMD      0x10   // UI → MCU: working 状态上报
#define WORKING_RX_CMD      0x11   // MCU → UI: 锅检测 + NTC 状态

// RX status 位定义
#define STATUS_POT_OK       0x01   // bit0: 1=有锅, 0=无锅
#define STATUS_NTC_OK       0x01   // bit0: 1=NTC正常, 0=NTC异常

// TX 帧 (9 字节 packed)
// [0xCA] [len=5] [cmd=0x10] [temp] [time_hi] [time_lo] [mode] [CRC] [0xCB]
#pragma pack(push, 1)
typedef struct {
    unsigned char header;    // 0xCA
    unsigned char length;    // 5
    unsigned char cmd;       // 0x10
    unsigned char temp;      // 温度 90~230
    unsigned char time_hi;   // 剩余秒数高字节
    unsigned char time_lo;   // 剩余秒数低字节
    unsigned char mode;      // 食物模式 0~9
    unsigned char crc;       // 校验和
    unsigned char eof;       // 0xCB
} working_tx_t;
#pragma pack(pop)

// ============================================================
// 烹饪状态（Smart2/MunualMode 传入 working）
// ============================================================
extern int g_cook_total_sec;
extern int g_cook_remain_sec;
extern int g_cook_temp;
extern int g_cook_mode;

// ============================================================
// working 页面 RX 状态（serial_msg_cb 写入，working 页面读取）
// ============================================================
extern int g_pot_status;     // 0=无锅, 1=有锅
extern int g_ntc_status;     // 0=异常, 1=正常

void working_custom_reset(void);
void working_custom_pause(void);   // 错误跳转时暂停计时（保留剩余时间）

#ifdef __cplusplus
}
#endif

#endif
