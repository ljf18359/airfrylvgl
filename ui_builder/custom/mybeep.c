/*
 * mybeep.c — 蜂鸣器驱动（IO 模拟 PWM）
 *
 * 依赖：RT-Thread (rt_pin_xxx, rt_hw_us_delay)
 * 说明：用 GPIO 翻转 + 微秒延时模拟 PWM，无需硬件定时器/PWM 外设。
 *       阻塞式实现，适用短提示音场景（< 500ms）。
 *       内置重入防护，连续触发只响一次。
 */

#include "mybeep.h"
#include <stdbool.h>

#ifdef __RTTHREAD__
#include <rtthread.h>
#include <rtdevice.h>
#include <rthw.h>

// ============================================================
// 硬件配置（根据实际 PCB 修改）
// ============================================================
extern int hal_gpio_name2pin(const char *name);
#define BEEP_PIN         hal_gpio_name2pin("PE.13")
#define BEEP_OFF_LEVEL   PIN_LOW

// ============================================================
// 重入防护
// ============================================================
static volatile bool g_beep_active = false;

// ============================================================
// 真机实现（IO 模拟 PWM）
// ============================================================

void beep_pwm_init(void)
{
    rt_pin_mode(BEEP_PIN, PIN_MODE_OUTPUT);
    rt_pin_write(BEEP_PIN, BEEP_OFF_LEVEL);
}

void beep_pwm_start(uint32_t freq, uint32_t time_ms)
{
    if (g_beep_active) return;
    g_beep_active = true;

    uint32_t half_us = 1000000 / freq / 2;  // 半周期微秒
    uint32_t total   = time_ms * 1000;      // 总时长微秒
    uint32_t used    = 0;

    while (used < total) {
        rt_pin_write(BEEP_PIN, 1);
        rt_hw_us_delay(half_us);
        rt_pin_write(BEEP_PIN, 0);
        rt_hw_us_delay(half_us);
        used += half_us * 2;
    }

    rt_pin_write(BEEP_PIN, BEEP_OFF_LEVEL);
    g_beep_active = false;
}

void beep_pwm_short(void)
{
    beep_pwm_start(2770, 120);
}

#else  /* __RTTHREAD__ */

// ============================================================
// 模拟器空桩（无实际硬件操作）
// ============================================================

void beep_pwm_init(void) {}
void beep_pwm_start(uint32_t freq, uint32_t time_ms) { (void)freq; (void)time_ms; }
void beep_pwm_short(void) {}

#endif /* __RTTHREAD__ */
