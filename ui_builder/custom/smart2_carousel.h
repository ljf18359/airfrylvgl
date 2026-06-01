/*
 * smart2_carousel.h
 *
 * Smart2 页面循环滑动轮播模块
 * 功能：7张食物卡片横向循环滑动（首尾相连），支持手势拖拽、松手动画、点击判定
 *       松手后自动吸附到最近整卡位置，每次恰好显示 4 张完整卡片
 *
 * 作者：自定义代码（custom 目录）
 * 日期：2026-05-21
 * 版本：2.0.0
 */

#ifndef SMART2_CAROUSEL_H
#define SMART2_CAROUSEL_H

#ifdef __cplusplus
extern "C" {
#endif

#include "lvgl.h"

/* ============================================================
 * 宏定义 - 可根据实际UI尺寸调整
 * ============================================================ */

/* 卡片数量 */
#define CAROUSEL_CARD_NUM       10

/* 卡片宽度（像素） */
#define CARD_WIDTH_PX           160

/* 卡片间距（像素） */
#define CARD_GAP_PX             0

/* 完整卡片步长 = 宽度 + 间距 */
#define CARD_STEP_PX            (CARD_WIDTH_PX + CARD_GAP_PX)

/* 滑动判定阈值（像素） */
#define SWIPE_THRESHOLD_PX      30

/* 动画帧周期（毫秒） */
#define ANIM_PERIOD_MS          16

/* 动画收敛系数（0~256），越大收敛越快。256 表示每帧走完剩余距离 */
#define ANIM_EASE_SHIFT         64

/* 动画结束阈值（像素），剩余距离 <= 此值时直接对齐 */
#define ANIM_DEADZONE_PX        0

/* 每屏可见卡片数量 */
#define CAROUSEL_VISIBLE_COUNT  4

/* 吸附点间距（像素），等于 UI builder 中相邻卡片的实际间距 */
#define CAROUSEL_SNAP_STEP_PX   180

/* 滑动边界（像素偏移量） */
#define CAROUSEL_MAX_OFFSET_PX  0
#define CAROUSEL_MIN_OFFSET_PX  (-((CAROUSEL_CARD_NUM - CAROUSEL_VISIBLE_COUNT) * CAROUSEL_SNAP_STEP_PX))

/* 吸附点个数 = 总卡片数 - 可见卡片数 + 1 */
#define CAROUSEL_SNAP_COUNT     (CAROUSEL_CARD_NUM - CAROUSEL_VISIBLE_COUNT + 1)

/* ============================================================
 * 公开接口
 * ============================================================ */

void carousel_init(void);
void carousel_deinit(void);
bool carousel_is_swiped(void);

#ifdef __cplusplus
}
#endif

#endif /* SMART2_CAROUSEL_H */
