/*
 * working_custom.c — working 页面自定义逻辑
 *
 * 功能：
 *   1. 100ms 倒计时 + 时间数码管更新 + 进度弧动画
 *   2. 翻锅提醒：1/3 时间时切换提示文字 + 500ms/2500ms 蜂鸣 ×10
 *   3. 工作结束：时间归零时提示文字 + 停止所有定时器
 *   4. TX 200ms 上报 MCU
 */

#include "working_custom.h"
#include "custom.h"
#include "aic_lang.h"

// ============================================================
// 全局烹饪状态
// ============================================================
int g_cook_total_sec   = 0;
int g_cook_remain_sec  = 0;
int g_cook_temp         = 200;
int g_cook_mode         = 0;
int g_pot_status        = 1;   // 默认有锅
int g_ntc_status        = 1;   // 默认正常

static lv_timer_t *g_working_timer = NULL;
static lv_timer_t *g_tx_timer      = NULL;
static lv_obj_t *g_progress_circle = NULL;
static int g_total_tenths   = 0;
static int g_remain_tenths  = 0;

// 翻锅提醒状态
static lv_timer_t *g_flip_beep_timer = NULL;
static int g_flip_beep_count         = 0;
static bool g_flip_active            = false;
static bool g_flip_done              = false;

// 暂停恢复标志（错误跳转时暂停，恢复时继续）
static bool g_working_was_paused     = false;

// ============================================================
// 内部辅助
// ============================================================

static void update_time_display(working_t *scr, int remain_sec)
{
    int min = remain_sec / 60;
    int sec = remain_sec % 60;

    lv_label_set_text(scr->minShi,  aic_get_translation(S0 + (min / 10)));
    lv_label_set_text(scr->minG,    aic_get_translation(S0 + (min % 10)));
    lv_label_set_text(scr->miaoShi, aic_get_translation(S0 + (sec / 10)));
    lv_label_set_text(scr->miaoG,   aic_get_translation(S0 + (sec % 10)));
}

static void update_progress_arc(void)
{
    if (g_total_tenths <= 0 || g_progress_circle == NULL) return;

    int used = g_total_tenths - g_remain_tenths;
    if (used < 0) used = 0;
    if (used > g_total_tenths) used = g_total_tenths;

    // arc 角度（整数度）+ LED 位置（浮点，丝滑）
    int angle = (int)((int64_t)used * 360 / g_total_tenths);
    lv_arc_set_angles(g_progress_circle, 90, 90 + angle);

    working_t *scr = working_get(&ui_manager);
    if (scr->LED != NULL) {
        float angle_f = used * 360.0f / g_total_tenths;
        float rad = (90.0f + angle_f) * 3.14159f / 180.0f;
        int r = 192;
        int cx = 427;
        int cy = 215;
        int x = cx + (int)(r * cosf(rad)) - 9;
        int y = cy + (int)(r * sinf(rad)) - 9;
        lv_obj_set_pos(scr->LED, x, y);
    }
}

static void update_temp_labels(working_t *scr, int32_t temp)
{
    int32_t bai = temp / 100;
    if (bai > 0) {
        lv_label_set_text(scr->tempBai, aic_get_translation(S0 + bai));
    } else {
        lv_label_set_text(scr->tempBai, "");
    }
    lv_label_set_text(scr->tempShi, aic_get_translation(S0 + ((temp / 10) % 10)));
    lv_label_set_text(scr->TempG,   aic_get_translation(S0 + (temp % 10)));
}

// ============================================================
// 翻锅提醒蜂鸣定时器（每 3s 触发一次：500ms 响 + 2500ms 停）
// ============================================================

static void flip_beep_timer_cb(lv_timer_t *timer)
{
    g_flip_beep_count++;
    beep_pwm_start(2770, 500);

    if (g_flip_beep_count >= 10) {
        lv_timer_del(timer);
        g_flip_beep_timer = NULL;
        g_flip_active = false;
        g_flip_done = true;

        working_t *scr = working_get(&ui_manager);
        if (scr->tishi != NULL) {
            lv_label_set_text(scr->tishi, aic_get_translation(work));
        }
    }
}

// ============================================================
// 倒计时定时器回调（每 100ms 触发）
// ============================================================

static void working_countdown_timer(lv_timer_t *timer)
{
    working_t *scr = working_get(&ui_manager);

    g_remain_tenths -= WORKING_TEST_SPEED;
    if (g_remain_tenths < 0) {
        g_remain_tenths = 0;
    }

    update_time_display(scr, g_remain_tenths / 10);
    update_progress_arc();

    // 翻锅提醒：剩余时间到达 1/3 时触发
    if (!g_flip_done && !g_flip_active && g_total_tenths > 0) {
        int one_third = g_total_tenths / 3;
        if (g_remain_tenths <= one_third && g_remain_tenths > 0) {
            g_flip_active = true;
            g_flip_beep_count = 0;
            lv_label_set_text(scr->tishi, aic_get_translation(fanguo));
            // 第一声立即响
            beep_pwm_start(2770, 500);
            g_flip_beep_count = 1;
            g_flip_beep_timer = lv_timer_create(flip_beep_timer_cb, 3000, NULL);
        }
    }

    if (g_remain_tenths <= 0) {
        // 停止翻锅蜂鸣（如果还在响）
        if (g_flip_beep_timer != NULL) {
            lv_timer_del(g_flip_beep_timer);
            g_flip_beep_timer = NULL;
        }
        g_flip_active = false;
        g_flip_done = true;
        lv_label_set_text(scr->tishi, aic_get_translation(gzjieshu));

        lv_timer_del(timer);
        g_working_timer = NULL;
    }
}

// ============================================================
// TX 定时器回调（每 200ms 发送 working 状态）
// ============================================================

static void working_tx_timer(lv_timer_t *timer)
{
#ifdef __RTTHREAD__
    if (g_uart_device == NULL) return;

    working_tx_t tx;
    tx.header = UART_FRAME_HEAD;   // 0xCA
    tx.length = 5;
    tx.cmd    = WORKING_TX_CMD;    // 0x10

    int temp = g_cook_temp;
    if (temp < 0) temp = 0;
    if (temp > 255) temp = 255;
    tx.temp = (unsigned char)temp;

    int remain_sec = g_remain_tenths / 10;
    if (remain_sec < 0) remain_sec = 0;
    tx.time_hi = (unsigned char)((remain_sec >> 8) & 0xFF);
    tx.time_lo = (unsigned char)(remain_sec & 0xFF);

    int mode = g_cook_mode;
    tx.mode = (unsigned char)mode;

    tx.crc = tx.header + tx.length + tx.cmd
           + tx.temp + tx.time_hi + tx.time_lo + tx.mode;
    tx.eof = UART_FRAME_END;       // 0xCB

    uart_device_send(g_uart_device, (unsigned char *)&tx, sizeof(working_tx_t));
#endif
}

// ============================================================
// 弱符号覆盖：页面加载初始化
// ============================================================

void working_custom_load_start(void)
{
    g_current_screen_id = SCREEN_ID_WORKING;
    working_t *scr = working_get(&ui_manager);

    // ---- 进度环（2 层 + 尾灯）----

    // 第1层：蓝色轨道环 (15px)
    lv_obj_t *blue_ring = lv_obj_create(scr->zidingiyi);
    lv_obj_set_size(blue_ring, 400, 400);
    lv_obj_set_pos(blue_ring, 0, 0);
    lv_obj_set_style_radius(blue_ring, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(blue_ring, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(blue_ring, 15, LV_PART_MAIN);
    lv_obj_set_style_border_color(blue_ring, lv_color_hex(0x00aaff), LV_PART_MAIN);
    lv_obj_set_style_border_opa(blue_ring, 100, LV_PART_MAIN);

    // 第2层：绿色进度弧 (15px)，与蓝环同宽，覆盖蓝环
    g_progress_circle = lv_arc_create(scr->zidingiyi);
    lv_obj_set_size(g_progress_circle, 400, 400);
    lv_obj_set_pos(g_progress_circle, 0, 0);
    lv_obj_remove_style(g_progress_circle, NULL, LV_PART_KNOB);
    lv_arc_set_mode(g_progress_circle, LV_ARC_MODE_NORMAL);
    lv_arc_set_range(g_progress_circle, 0, 360);
    lv_arc_set_bg_angles(g_progress_circle, 90, 450);
    lv_arc_set_angles(g_progress_circle, 90, 90);
    lv_arc_set_value(g_progress_circle, 0);
    lv_obj_set_style_arc_opa(g_progress_circle, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_arc_color(g_progress_circle, lv_color_hex(0xFF3333), LV_PART_INDICATOR);
    lv_obj_set_style_arc_width(g_progress_circle, 15, LV_PART_INDICATOR);
    lv_obj_set_style_arc_opa(g_progress_circle, 240, LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(g_progress_circle, true, LV_PART_INDICATOR);

    // LED 初始显示在 6 点钟方向
    lv_obj_set_pos(scr->LED, 418, 398);  // 屏幕坐标: cx=427,cy=215, r=192, 90°→ (427, 407), -9

    // ---- 从 Smart2 传入的烹饪数据（时间、温度、模式）----
    if (g_working_was_paused) {
        // 从错误页恢复：沿用暂停时保存的剩余时间，不重置
        g_working_was_paused = false;
        g_total_tenths  = g_cook_total_sec * 10;
        g_remain_tenths = g_cook_remain_sec * 10;
    } else if (g_cook_total_sec == 0) {
        g_cook_total_sec  = 10 * 60;
        g_cook_remain_sec = 10 * 60;
        g_total_tenths  = g_cook_total_sec * 10;
        g_remain_tenths = g_cook_remain_sec * 10;
    } else {
        g_total_tenths  = g_cook_total_sec * 10;
        g_remain_tenths = g_cook_remain_sec * 10;
    }
    update_temp_labels(scr, g_cook_temp);
    if (g_cook_mode != 0) {
        lv_label_set_text(scr->mode, aic_get_translation(g_cook_mode));
    }

    // ---- 初始化时间显示 ----
    update_time_display(scr, g_cook_remain_sec);

    // ---- 启动 100ms 倒计时 ----
    if (g_working_timer != NULL) {
        lv_timer_del(g_working_timer);
    }
    g_working_timer = lv_timer_create(working_countdown_timer, 100, NULL);

    // ---- 启动 200ms TX 上报 ----
    if (g_tx_timer != NULL) {
        lv_timer_del(g_tx_timer);
    }
    g_tx_timer = lv_timer_create(working_tx_timer, 200, NULL);
}

// ============================================================
// 错误跳转时暂停计时（保留剩余时间，等恢复后继续）
// ============================================================

void working_custom_pause(void)
{
    if (g_working_timer != NULL) {
        lv_timer_del(g_working_timer);
        g_working_timer = NULL;
    }
    if (g_tx_timer != NULL) {
        lv_timer_del(g_tx_timer);
        g_tx_timer = NULL;
    }
    if (g_flip_beep_timer != NULL) {
        lv_timer_del(g_flip_beep_timer);
        g_flip_beep_timer = NULL;
    }
    // 保存当前剩余时间到持久变量
    g_cook_remain_sec = g_remain_tenths / 10;
    g_working_was_paused = true;
}

// ============================================================
// 页面退出时重置
// ============================================================

void working_custom_reset(void)
{
    if (g_working_timer != NULL) {
        lv_timer_del(g_working_timer);
        g_working_timer = NULL;
    }
    if (g_tx_timer != NULL) {
        lv_timer_del(g_tx_timer);
        g_tx_timer = NULL;
    }
    if (g_flip_beep_timer != NULL) {
        lv_timer_del(g_flip_beep_timer);
        g_flip_beep_timer = NULL;
    }
    g_cook_total_sec  = 0;
    g_cook_remain_sec = 0;
    g_cook_temp       = 200;
    g_cook_mode       = 0;
    g_flip_beep_count = 0;
    g_flip_active     = false;
    g_flip_done       = false;
    g_working_was_paused = false;
}
