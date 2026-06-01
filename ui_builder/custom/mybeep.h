#ifndef __MYBEEP_H
#define __MYBEEP_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// 蜂鸣器 GPIO 初始化
void beep_pwm_init(void);

// 启动蜂鸣器：频率Hz，时长ms（带重入防护，同时只响一次）
void beep_pwm_start(uint32_t freq_hz, uint32_t duration_ms);

// 短提示音：2770Hz 300ms
void beep_pwm_short(void);

#ifdef __cplusplus
}
#endif

#endif
