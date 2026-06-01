/*
 * smart2_carousel.c
 *
 * Smart2 页面横向滑动轮播模块 - 实现文件
 *
 * 功能说明：
 *   7 张食物卡片横向有界滑动（最左 ctr1，最右 ctr7）。
 *   - 手指拖拽时所有卡片跟随移动，到达边界即停
 *   - 松手后向滑动方向吸附到最近整卡位置（每次显示恰好 4 张完整卡片）
 *   - 滑动时阻止 click 跳转页面，点击时正常跳转
 *
 * 作者：自定义代码（custom 目录）
 * 日期：2026-05-22
 * 版本：2.1.0
 */

#include "smart2_carousel.h"
#include "custom.h"
#include "working_custom.h"
#include "aic_lang.h"
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

/*
 * ============================================================
 * 坐标系定义
 * ============================================================
 *
 * 10张卡片 ctr1~ctr10，base_x = [0, 180, 360, 540, 720, 900, 1080, 1260, 1440, 1620]
 * (这些是 Smart2_create 中 lv_obj_set_pos 设置的值，从 LVGL 读取)
 *
 * display_x[i] = base_x[i] + pixel_offset   (无 wrap，有界)
 *
 * pixel_offset 范围: [CAROUSEL_MIN_OFFSET_PX, CAROUSEL_MAX_OFFSET_PX]
 *
 * container huadong 宽 700px, 卡片宽 160px
 * 可见范围: 卡片左边缘在 [0, 540] = [0, 700-160]
 *
 * swipe_dir 方向定义:
 *   -1 = 左滑 (手指右→左, dx<0, offset 减小)
 *    1 = 右滑 (手指左→右, dx>0, offset 增大)
 *    0 = 无滑动 (初始状态)
 *
 * 7个吸附点:
 *   snap_points = {0, -180, -360, -540, -720, -900, -1080}  (从大到小)
 */

// 吸附点数组，从大到小排列，公式: snap_points[i] = -(i * CAROUSEL_SNAP_STEP_PX)
static const int32_t snap_points[CAROUSEL_SNAP_COUNT] = {0, -180, -360, -540, -720, -900, -1080};

/* ============================================================
 * 模块内部全局变量
 * ============================================================ */

/* 轮播状态结构体 */
typedef struct {
    lv_obj_t   *cards[CAROUSEL_CARD_NUM]; // 7张卡片的 LVGL 对象指针
    lv_obj_t   *screen_obj;               // 所属屏幕对象(用于页面重建检测)
    int16_t     base_x[CAROUSEL_CARD_NUM]; // 每张卡片在父容器中的初始X坐标
    int32_t     pixel_offset;              // 当前像素偏移量(叠加到base_x上)
    int32_t     cycle_width;               // (废弃,不再使用,保留兼容)
    int32_t     target_offset;             // 吸附动画的目标偏移量
    int16_t     press_x;                   // 手指按下时的X坐标
    int16_t     last_x;                    // 上一帧触摸X坐标(用于计算dx)
    int8_t      swipe_dir;                 // 滑动方向: -1=左滑, 1=右滑, 0=无
    bool        dragging;                  // 是否正在拖拽(超过阈值后置true)
    lv_timer_t *anim_timer;               // 吸附动画定时器(非空=动画进行中)
} carousel_t;

static carousel_t g_carousel;  // 全局单例
static bool g_swiped = false;  // 本次手势是否为滑动(true=滑动,阻止click)
static int8_t g_selected_card_idx = -1;  // 上一次点击选中的卡片索引(-1=无选中)

/* ============================================================
 * 内部辅助函数(前向声明)
 * ============================================================ */

static void update_card_positions(bool verify);
static void snap_directional(int direction);
static void update_dot_indicators(void);
static void carousel_press(void);
static void carousel_move(void);
static bool carousel_release(void);
static void clear_all_btn_pressed(void);
static bool queren_is_visible(void);
static void hide_queren(void);

/*
 * calc_display_x - 计算卡片在屏幕上的显示X坐标
 *
 * 公式: display_x = base_x + pixel_offset
 * base_x: 卡片在父容器中的原始位置 (0, 180, 360, ...)
 * pixel_offset: 当前滚动偏移 [-540, 0]
 *
 * 例: ctr4 base_x=540, offset=-180 → display_x = 360
 *     ctr7 base_x=1080, offset=-540 → display_x = 540
 */
static int32_t calc_display_x(int card_idx)
{
    return g_carousel.base_x[card_idx] + g_carousel.pixel_offset;
}

/* ============================================================
 * 滑动标志位接口
 * ============================================================ */

/*
 * carousel_is_swiped - 查询并清除滑动标志
 *
 * 调用一次后自动清除，用于 click 回调中判断本次手势是滑动还是点击:
 *   - 返回 true → 滑动，跳过 click 处理
 *   - 返回 false → 点击，执行 click 逻辑
 */
bool carousel_is_swiped(void)
{
    if (g_swiped) {
        g_swiped = false;
        return true;
    }
    return false;
}

/* ============================================================
 * 内部辅助函数实现
 * ============================================================ */

/*
 * carousel_press - 手指按下时的初始化
 *
 * 做的事情:
 *   1. 记录按下坐标(press_x, last_x)
 *   2. 重置 dragging 为 false (等待后续 move 超过阈值才置 true)
 *   3. 不动画(不杀 anim_timer), 避免虚假触控事件干扰动画
 */
static void carousel_press(void)
{
    lv_indev_t *indev = lv_indev_get_act();
    if (indev == NULL) {
        app_log("carousel_press: indev NULL!");
        return;
    }

    lv_point_t point;
    lv_indev_get_point(indev, &point);

    g_carousel.press_x  = point.x;  // 记录起始位置
    g_carousel.last_x   = point.x;  // 用于计算帧间增量
    g_carousel.dragging = false;    // 还没确认是拖拽

    app_log("carousel_press: x=%d off=%d timer=%p",
            point.x, (int)g_carousel.pixel_offset, g_carousel.anim_timer);
}

/*
 * carousel_move - 拖拽移动(每帧调用)
 *
 * 核心逻辑:
 *   1. 计算 dx = 当前X - 上一帧X (帧间增量)
 *   2. 计算 total_dx = 当前X - 按下X (总位移)
 *   3. 如果 |total_dx| >= 阈值(30px), 确认进入拖拽模式
 *      - 记录 swipe_dir (左滑=-1, 右滑=1)
 *      - 首次进入时: 清除按钮状态、隐藏确认弹窗、杀掉动画定时器
 *   4. pixel_offset += dx, 夹紧到 [CAROUSEL_MIN_OFFSET_PX, CAROUSEL_MAX_OFFSET_PX]
 *   5. 更新所有卡片显示位置
 */
static void carousel_move(void)
{
    lv_indev_t *indev = lv_indev_get_act();
    if (indev == NULL) return;

    lv_point_t point;
    lv_indev_get_point(indev, &point);

    int16_t dx = point.x - g_carousel.last_x;        // 帧间偏移
    int16_t total_dx = point.x - g_carousel.press_x; // 总偏移(相对按下点)

    // 超过阈值 → 确认是拖拽
    if (abs(total_dx) >= SWIPE_THRESHOLD_PX) {
        // 根据总位移方向设定滑动方向
        // total_dx < 0 → 手指在按下点左侧 → 左滑
        // total_dx > 0 → 手指在按下点右侧 → 右滑
        g_carousel.swipe_dir = (total_dx < 0) ? -1 : 1;

        if (!g_carousel.dragging) {
            // 首次进入拖拽:
            clear_all_btn_pressed();  // 清除所有按钮的 pressed 状态
            hide_queren();            // 隐藏确认弹窗
            if (g_carousel.anim_timer != NULL) {
                // 杀掉正在进行的吸附动画，让用户自由拖拽
                app_log("carousel_move: stop anim for drag, off=%d target=%d",
                        (int)g_carousel.pixel_offset,
                        (int)g_carousel.target_offset);
                lv_timer_del(g_carousel.anim_timer);
                g_carousel.anim_timer = NULL;
            }
        }
        g_carousel.dragging = true;  // 标记为拖拽中
    }

    // 还没超过阈值 → 不移动卡片
    if (!g_carousel.dragging) {
        g_carousel.last_x = point.x;
        return;
    }

    // 计算新偏移并夹紧到边界
    int32_t new_offset = g_carousel.pixel_offset + dx;
    if (new_offset > CAROUSEL_MAX_OFFSET_PX) new_offset = CAROUSEL_MAX_OFFSET_PX;  // 右边界：不能超过0
    if (new_offset < CAROUSEL_MIN_OFFSET_PX) new_offset = CAROUSEL_MIN_OFFSET_PX;  // 左边界：不能超过-540

    g_carousel.pixel_offset = new_offset;
    update_card_positions(false);  // 更新所有卡片位置(不验证)
    g_carousel.last_x = point.x;   // 记录本帧坐标供下帧计算dx

    app_log("carousel_move: dx=%d off=%d", dx, (int)new_offset);
}

/*
 * clear_all_btn_pressed - 清除7个食物按钮的 pressed 状态
 *
 * 防止拖拽后按钮残留按下态高亮
 */
static void clear_all_btn_pressed(void)
{
    Smart2_t *scr = Smart2_get(&ui_manager);
    lv_obj_remove_state(scr->niupaikey, LV_STATE_PRESSED);
    lv_obj_remove_state(scr->shutiaokey, LV_STATE_PRESSED);
    lv_obj_remove_state(scr->jichikey,  LV_STATE_PRESSED);
    lv_obj_remove_state(scr->tudoukey,  LV_STATE_PRESSED);
    lv_obj_remove_state(scr->shucaikey, LV_STATE_PRESSED);
    lv_obj_remove_state(scr->pisakey,   LV_STATE_PRESSED);
    lv_obj_remove_state(scr->dangaokey, LV_STATE_PRESSED);
    lv_obj_remove_state(scr->kaojikey,  LV_STATE_PRESSED);
    lv_obj_remove_state(scr->jiedongkey, LV_STATE_PRESSED);
    lv_obj_remove_state(scr->fishkey,   LV_STATE_PRESSED);
}

/*
 * ============================================================
 * 边框管理
 * ============================================================
 *
 * 核心状态: g_selected_card_idx
 *   -1             = 还没有卡片被"点击选中"过
 *    0 ~ CARD_NUM-1 = 最后一次点击(按下+松手没滑动)选中的卡片索引
 *
 * 什么时候改 g_selected_card_idx?
 *   只在 released 且 was_swipe==false(点击)时设置 = 当前卡片索引
 *   滑动(was_swipe==true)不改变它,保留上次选中的卡片
 *
 * update_displayed_border() 优先级:
 *   1. g_selected_card_idx 对应的卡片在屏幕内 → 亮它
 *   2. g_selected_card_idx 对应的卡片不在屏幕内 → 朝可见区方向
 *      找最近的可见卡片亮它 (nearest_visible_card_idx)
 *   3. g_selected_card_idx == -1(没选中过) → 亮第一个可见卡片
 *      (first_visible_card_idx)
 *   4. 一张可见卡片都没有 → 不亮任何边框
 */

// 统一设置10个按钮的边框宽度 (width=0 全部隐藏, width=2 显示)
static void set_all_btn_borders(int32_t width)
{
    Smart2_t *scr = Smart2_get(&ui_manager);
    lv_obj_t *btns[] = {
        scr->niupaikey, scr->shutiaokey, scr->jichikey,
        scr->tudoukey,  scr->shucaikey,  scr->pisakey,
        scr->dangaokey, scr->kaojikey,   scr->jiedongkey,
        scr->fishkey
    };
    for (int i = 0; i < 10; i++) {
        if (btns[i] != NULL) {
            lv_obj_set_style_border_width(btns[i], width, LV_PART_MAIN | LV_STATE_DEFAULT);
        }
    }
}

// 判断某张卡片至少部分在屏幕内
// 可见条件: display_x > -160(右边还有残留) 且 < 700(没超出容器右边)
static bool card_is_visible(int idx)
{
    if (idx < 0 || idx >= CAROUSEL_CARD_NUM) return false;
    int32_t x = calc_display_x(idx);
    // 完整可见范围：左边缘不小于0，不超过容器右边界
    return (x >= 0 && x < 700);
}

// 找第一张可见卡片(与 card_is_visible 判断标准一致)
// 用于 g_selected_card_idx==-1 时的兜底
static int first_visible_card_idx(void)
{
    for (int i = 0; i < CAROUSEL_CARD_NUM; i++) {
        if (card_is_visible(i)) return i;
    }
    return -1;
}

// 通过卡片索引找到对应的按钮对象
// btn顺序: [niupaikey, shutiaokey, jichikey, tudoukey, shucaikey,
//            pisakey, dangaokey, kaojikey, jiedongkey, fishkey]
static lv_obj_t *get_btn_by_idx(int idx)
{
    Smart2_t *scr = Smart2_get(&ui_manager);
    lv_obj_t *btns[] = {
        scr->niupaikey, scr->shutiaokey, scr->jichikey,
        scr->tudoukey,  scr->shucaikey,  scr->pisakey,
        scr->dangaokey, scr->kaojikey,   scr->jiedongkey,
        scr->fishkey
    };
    if (idx < 0 || idx >= 10) return NULL;
    return btns[idx];
}

// 从 from_idx 出发朝可见区方向找最近的可见卡片
// from_idx 的卡片在屏幕左边(x<0) → 向右找(索引递增)
// from_idx 的卡片在屏幕右边(x>=700) → 向左找(索引递减)
// 例: ctr1(idx=0)滑出左边 → 向右找ctr2、ctr3...
//     ctr7(idx=6)滑出右边 → 向左找ctr6、ctr5...
// 修复版：正确判断 左出界 / 右出界
static int nearest_visible_card_idx(int from_idx)
{
    int32_t x = calc_display_x(from_idx);
    
    // 1. 卡片被推出【左侧屏幕】(x < 0) → 向右找下一张可见
    if (x < 0) {
        for (int i = from_idx + 1; i < CAROUSEL_CARD_NUM; i++) {
            if (card_is_visible(i)) return i;
        }
    }
    // 2. 卡片被推出【右侧屏幕】(x >= 700) → 向左找上一张可见
    else if (x >= 700) {
        for (int i = from_idx - 1; i >= 0; i--) {
            if (card_is_visible(i)) return i;
        }
    }
    
    return -1;
}
// 核心函数: 根据当前状态决定哪个按钮显示边框
// 规则见本段顶部注释
static void update_displayed_border(void)
{
    set_all_btn_borders(0);  // 先全部清掉,保证同时只有一个边框亮

    int show_idx = -1;

    if (g_selected_card_idx >= 0) {
        // 有选中的卡片
        if (card_is_visible(g_selected_card_idx)) {
            // 选中卡片还在屏幕内 → 亮它
            show_idx = g_selected_card_idx;
        } else {
            // 选中卡片被滑出屏幕了 → 找最近的可见卡片
            show_idx = nearest_visible_card_idx(g_selected_card_idx);
        }
    }

    // 没选中过 或 最近的也没找到 → 兜底: 亮第一个可见卡片
    if (show_idx < 0) show_idx = first_visible_card_idx();

    // 一张可见的都没有 → 不亮
    if (show_idx < 0) return;

    lv_obj_t *btn = get_btn_by_idx(show_idx);
    if (btn != NULL) {
        lv_obj_set_style_border_width(btn, 2, LV_PART_MAIN | LV_STATE_DEFAULT);
    }
}

/*
 * carousel_release - 松手处理
 *
 * 三种情况:
 *   1. 拖拽中松手 → 向滑动方向吸附 + 更新LED
 *   2. 动画被中断(动画没了但offset≠target) → 重新吸附
 *   3. offset不在对齐位置(兜底) → 强制吸附
 *
 * 返回 true = 本次手势是滑动, false = 点击
 */
static bool carousel_release(void)
{
    // 情况1: 正在拖拽中松手 → 吸附到方向最近整卡
    if (g_carousel.dragging) {
        snap_directional(g_carousel.swipe_dir);  // 向滑动方向吸附
        update_dot_indicators();                  // 更新LED方向指示
        g_carousel.dragging = false;
        g_swiped = true;
        clear_all_btn_pressed();
        return true;
    }

    // 情况2: 动画被中断(如触控异常产生的虚假事件) → 重新吸附
    if (g_carousel.anim_timer == NULL
        && g_carousel.pixel_offset != g_carousel.target_offset) {
        app_log("carousel_release: anim interrupted, re-snap off=%d target=%d",
                (int)g_carousel.pixel_offset, (int)g_carousel.target_offset);
        snap_directional(g_carousel.swipe_dir);
        g_swiped = true;
        clear_all_btn_pressed();
        return true;
    }

    // 情况3: 兜底 - 不在对齐位置(长按期间被虚假事件重置了dragging)
    if (g_carousel.anim_timer == NULL
        && g_carousel.pixel_offset != g_carousel.target_offset) {
        app_log("carousel_release: off-snap offset=%d target=%d",
                (int)g_carousel.pixel_offset, (int)g_carousel.target_offset);
        snap_directional(g_carousel.swipe_dir);
        g_swiped = true;
        clear_all_btn_pressed();
        return true;
    }

    return false;  // 不是滑动,是点击
}

/*
 * ensure_cards_ready - 延迟初始化(首次触控时调用)
 *
 * 为什么延迟初始化:
 *   carousel_init() 在程序启动时就执行了,但 Smart2 页面可能还没创建
 *   所以等首次触控事件到来时,从 LVGL 读取卡片对象和坐标
 *
 * 页面重建检测:
 *   如果 screen_obj 变了(页面被销毁重建),重新初始化
 */
static bool ensure_cards_ready(void)
{
    Smart2_t *scr = Smart2_get(&ui_manager);

    if (scr->obj == NULL || scr->ctr1 == NULL) {
        return false;  // 页面还没创建好
    }

    // 页面重建检测: screen_obj变了说明页面被销毁后重建
    if (g_carousel.screen_obj != NULL && g_carousel.screen_obj != scr->obj) {
        app_log("carousel: screen recreated, re-init (was off=%d)",
                (int)g_carousel.pixel_offset);
        if (g_carousel.anim_timer != NULL) {
            lv_timer_del(g_carousel.anim_timer);
            g_carousel.anim_timer = NULL;
        }
        memset(g_carousel.cards, 0, sizeof(g_carousel.cards));
        g_carousel.screen_obj = NULL;
        g_carousel.pixel_offset = 0;
        g_carousel.target_offset = 0;
    }

    // 已经初始化过且页面没变 → 直接返回
    if (g_carousel.cards[0] != NULL) {
        return true;
    }

    // ---- 首次初始化 ----

    // 获取7张卡片的 LVGL 对象指针
    g_carousel.cards[0] = scr->ctr1;
    g_carousel.cards[1] = scr->ctr2;
    g_carousel.cards[2] = scr->ctr3;
    g_carousel.cards[3] = scr->ctr4;
    g_carousel.cards[4] = scr->ctr5;
    g_carousel.cards[5] = scr->ctr6;
    g_carousel.cards[6] = scr->ctr7;
    g_carousel.cards[7] = scr->ctr8;
    g_carousel.cards[8] = scr->ctr9;
    g_carousel.cards[9] = scr->ctr10;
    g_carousel.screen_obj = scr->obj;

    // 从 LVGL 读取每张卡片在父容器中的实际 X 坐标
    // Smart2_create 中设置: ctr1 到 ctr7 的 base_x 从 0 递增到 1080
    for (int i = 0; i < CAROUSEL_CARD_NUM; i++) {
        g_carousel.base_x[i] = lv_obj_get_x(g_carousel.cards[i]);
    }

    // 计算循环总宽度(现在不再用于循环,保留兼容)
    g_carousel.cycle_width = CAROUSEL_CARD_NUM
                           * (g_carousel.base_x[1] - g_carousel.base_x[0]);

    // 初始偏移为0: ctr1 在左边缘, ctr1-4 可见
    g_carousel.pixel_offset = 0;
    g_carousel.target_offset = 0;

    app_log("carousel: init ok, base_x=[%d,%d,%d,%d,%d,%d,%d,%d,%d,%d] cycle=%d",
            g_carousel.base_x[0], g_carousel.base_x[1],
            g_carousel.base_x[2], g_carousel.base_x[3],
            g_carousel.base_x[4], g_carousel.base_x[5],
            g_carousel.base_x[6], g_carousel.base_x[7],
            g_carousel.base_x[8], g_carousel.base_x[9],
            (int)g_carousel.cycle_width);

    update_dot_indicators();  // 初始化LED(全暗,去光晕)
    return true;
}

/*
 * update_card_positions - 将内部状态同步到 LVGL 控件位置
 *
 * 对每张卡片调用 calc_display_x(i) 算目标位置, 然后 lv_obj_set_x
 * verify=true 时额外回读验证写入是否生效
 */
static void update_card_positions(bool verify)
{
    for (int i = 0; i < CAROUSEL_CARD_NUM; i++) {
        if (g_carousel.cards[i] == NULL) continue;

        int32_t new_x = calc_display_x(i);  // base_x + pixel_offset
        lv_obj_set_x(g_carousel.cards[i], new_x);

        if (verify) {
            // 回读验证: 防止 LVGL 内部状态不一致
            int32_t readback = lv_obj_get_x(g_carousel.cards[i]);
            if (readback != new_x) {
                app_log("VERIFY FAIL ctr%d: set=%d got=%d off=%d",
                        i + 1, (int)new_x, (int)readback,
                        (int)g_carousel.pixel_offset);
            }
        }
    }
}

/*
 * anim_timer_cb - 吸附动画定时器回调
 *
 * 每帧(16ms)执行一次,从 pixel_offset 渐变到 target_offset
 *
 * 动画公式: step = (target - current) * 64 / 256
 *   即每帧走剩余距离的1/4,产生缓出效果(越接近越慢)
 *
 * 到达目标后: 删除定时器,设置 pixel_offset=target_offset, 精确对齐
 */
static void anim_timer_cb(lv_timer_t *timer)
{
    int32_t remain = g_carousel.target_offset - g_carousel.pixel_offset;

    // 足够接近 → 动画结束
    if (abs(remain) <= ANIM_DEADZONE_PX) {
        g_carousel.pixel_offset = g_carousel.target_offset;  // 精确对齐
        update_card_positions(true);
        app_log("anim: DONE off=%d", (int)g_carousel.pixel_offset);

        lv_timer_del(g_carousel.anim_timer);
        g_carousel.anim_timer = NULL;
        // 动画结束后重新检查: 选中卡片可能已移出屏幕,边框移到最近的可见卡片
        update_displayed_border();
        update_dot_indicators();  // LED反映最终停留位置
        return;
    }

    // 计算本帧步长: 剩余距离 * 64 / 256 = 剩余距离 / 4
    int32_t step = (remain * ANIM_EASE_SHIFT) / 256;
    if (step == 0) {
        step = (remain > 0) ? 1 : -1;  // 保证每帧至少移动1像素
    }

    g_carousel.pixel_offset += step;
    update_card_positions(false);  // 动画帧不需要验证

    app_log("anim: frame off=%d step=%d remain=%d",
            (int)g_carousel.pixel_offset, step, remain - step);
}

/*
 * start_anim_to - 启动吸附动画到指定目标偏移
 *
 * 如果已有动画在跑 → 跳过(target已经在之前的调用设置了)
 * 如果创建定时器失败 → 直接跳转到目标(兜底)
 */
static void start_anim_to(int32_t target)
{
    app_log("anim: START target=%d cur=%d",
            (int)target, (int)g_carousel.pixel_offset);

    g_carousel.target_offset = target;  // 先设置目标,如果动画已在跑会朝新目标去

    if (g_carousel.anim_timer != NULL) {
        app_log("anim: SKIP timer already running");
        return;  // 动画已经在跑,让它自己朝新target去
    }

    g_carousel.anim_timer = lv_timer_create(anim_timer_cb, ANIM_PERIOD_MS, NULL);
    if (g_carousel.anim_timer == NULL) {
        // 创建失败 → 直接跳转
        g_carousel.pixel_offset = target;
        g_carousel.target_offset = target;
        update_card_positions(true);
        app_log("anim: FALLBACK direct set off=%d", (int)target);
    }
}

/*
 * snap_directional - 向指定方向吸附到最近整卡位置
 *
 * snap_points = {0, -180, -360, -540} (从大到小排列)
 *
 * direction 参数:
 *   -1 (左滑): offset 应该减小(往负方向)
 *      找最大的 < off 的 snap 点 (遍历 0→N-1, 取第一个 < off)
 *      例: off=-100 → -180 (下一个向左)
 *      例: off=-540 → 找不到 < -540 的, target 保持 -540 (边界)
 *
 *    1 (右滑): offset 应该增大(往0方向)
 *      找最小的 > off 的 snap 点 (遍历 N-1→0, 取第一个 > off)
 *      例: off=-500 → -360 (下一个向右)
 *      例: off=0 → 找不到 > 0 的, target 保持 0 (边界)
 *
 *    0 (无方向): 找最近 snap (绝对值最小)
 */
static void snap_directional(int direction)
{
    int32_t off = g_carousel.pixel_offset;  // 当前偏移
    int32_t target = off;                    // 默认不变(已在边界)

    app_log("--- snap start: offset=%d dir=%d ---", (int)off, direction);

    if (direction == -1) {
        // 左滑: 找最大的 < off 的 snap 点
        // snap_points 从大到小 {0,-180,-360,-540}
        // 从前往后找第一个 < off 的 = 最大的满足条件的
        // 例: off=-100: 0<-100?N, -180<-100?Y → target=-180 ✓
        // 例: off=-540: 全部不满足 → target保持-540 (已在左边界) ✓
        for (int i = 0; i < CAROUSEL_SNAP_COUNT; i++) {
            if (snap_points[i] < off) {
                target = snap_points[i];
                break;
            }
        }
    } else if (direction == 1) {
        // 右滑: 找最小的 > off 的 snap 点
        // snap_points 从大到小 {0,-180,-360,-540}
        // 从后往前找第一个 > off 的 = 最小的满足条件的
        // 例: off=-500: -540>-500?N, -360>-500?Y → target=-360 ✓
        // 例: off=0: 全部不满足 → target保持0 (已在右边界) ✓
        for (int i = CAROUSEL_SNAP_COUNT - 1; i >= 0; i--) {
            if (snap_points[i] > off) {
                target = snap_points[i];
                break;
            }
        }
    } else {
        // direction==0: 无方向,找最近吸附(兜底)
        int32_t best = INT32_MAX;
        for (int i = 0; i < CAROUSEL_SNAP_COUNT; i++) {
            int32_t d = abs(snap_points[i] - off);
            if (d < best) { best = d; target = snap_points[i]; }
        }
    }

    app_log("  -> target=%d", (int)target);
    start_anim_to(target);  // 启动吸附动画
}

/*
 * update_dot_indicators - 更新轮播圆点指示器(LED1~LED4)
 *
 * LED 布局: LED1 LED2 LED3 LED4 (水平排列, 左→右)
 * 一次只亮一个灯,纯位置决定,与滑动方向无关
 *
 * 映射 (基于最左可见卡片):
 *   ctr1(idx=0) 可见 → LED1 亮 (左边界,显示ctr1-4,无法再左滑)
 *   ctr2~4可见     → LED2 亮 (偏左,显示ctr2-5 / ctr3-6 / ctr4-7)
 *   ctr5~6可见     → LED3 亮 (偏右,显示ctr5-8 / ctr6-9)
 *   ctr7(idx=6) 可见 → LED4 亮 (右边界,显示ctr7-10,无法再右滑)
 *
 * 亮度: 255=亮, 80=暗
 */
static void update_dot_indicators(void)
{
    Smart2_t *scr = Smart2_get(&ui_manager);
    if (scr->LED1 == NULL) return;

    int first = first_visible_card_idx();
    int led;
    if (first <= 0)      led = 0;  // LED1: 左边界 (ctr1-4)
    else if (first <= 3) led = 1;  // LED2: 偏左 (ctr2-5 ~ ctr4-7)
    else if (first <= 5) led = 2;  // LED3: 偏右 (ctr5-8 ~ ctr6-9)
    else                 led = 3;  // LED4: 右边界 (ctr7-10)

    lv_obj_t *leds[] = {scr->LED1, scr->LED2, scr->LED3, scr->LED4};
    for (int i = 0; i < 4; i++) {
        lv_obj_set_style_opa(leds[i], (i == led) ? 255 : 80,
                             LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_shadow_width(leds[i], 0, LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_shadow_width(leds[i], 0, LV_PART_INDICATOR | LV_STATE_DEFAULT);
        lv_obj_set_style_shadow_opa(leds[i], 0, LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_shadow_opa(leds[i], 0, LV_PART_INDICATOR | LV_STATE_DEFAULT);
    }
}

/* ============================================================
 * 弱符号覆盖 - 页面加载初始化
 * ============================================================
 *
 * AiUIBuilder 在 Smart2.c 中生成了弱函数:
 *   void __attribute__((weak)) Smart2_custom_load_start(void) {}
 *
 * 在 Smart2_create() 末尾通过 LV_EVENT_SCREEN_LOAD_START 事件触发调用.
 * 这里覆盖弱函数,在页面加载时统一初始化 LED 状态(全暗+去光晕).
 */

void Smart2_custom_load_start(void)
{
    extern screen_id_t g_current_screen_id;
    g_current_screen_id = SCREEN_ID_SMART2;

    Smart2_t *scr = Smart2_get(&ui_manager);
    if (scr->huadong != NULL) {
        lv_obj_remove_flag(scr->huadong, LV_OBJ_FLAG_SCROLLABLE);
    }
    set_all_btn_borders(0);
    g_selected_card_idx = -1;
    update_dot_indicators();
}

/* ============================================================
 * 弱符号覆盖 - huadong 空白区域手势
 * ============================================================
 *
 * Smart2.c 中 huadong 容器(700x400 空白区域,卡片父级)的3个事件:
 *   pressed → pressing → released
 *
 * 覆盖对应的弱函数实现滑动逻辑:
 *   - pressed:  延迟初始化 + 记录按下坐标
 *   - pressing: 拖拽移动(每帧)
 *   - released: 松手吸附
 */

void Smart2_huadong_custom_pressed(void)
{
    if (!ensure_cards_ready()) return;  // 确保卡片对象已准备好
    carousel_press();
}

void Smart2_huadong_custom_pressing(void)
{
    if (g_carousel.cards[0] == NULL) return;  // 卡片还没初始化
    carousel_move();
}

void Smart2_huadong_custom_released(void)
{
    if (g_carousel.cards[0] == NULL) return;
    bool was_swipe = carousel_release();
    if (!was_swipe) {
        // 点击空白区域 → 只关闭弹窗,不改选中状态
        hide_queren();
    } else {
        // 滑动后松手 → 刷新边框(恢复选中卡片/最近可见/第一个可见)
        update_displayed_border();
    }
}

/* ============================================================
 * 弱符号覆盖 - 食物按钮手势
 * ============================================================
 *
 * 宏 DEFINE_BTN_HANDLERS(name, idx) 为每个食物按钮生成3个回调:
 *
 * _custom_pressed(按下):
 *   1. 确保卡片已初始化
 *   2. 清掉所有边框, 只在被按的按钮上亮边框 (即时触觉反馈)
 *   3. 设置 g_selected_card_idx = idx (按下即跟踪,防止未点击时
 *      update_displayed_border 因 idx==-1 而兜底亮最左卡片)
 *   4. carousel_press() 记录按下坐标
 *
 * _custom_pressing(拖拽中每帧):
 *   carousel_move() 处理滑动
 *
 * _custom_released(松手):
 *   1. carousel_release() 判断是滑动还是点击
 *   2. 如果是点击(was_swipe==false):
 *      - 如果确认弹窗可见则关闭(点击另一张卡片时关旧弹窗)
 *      - 设置 g_selected_card_idx = idx (这张卡片被"选中")
 *   3. 如果是滑动(was_swipe==true):
 *      - 不改 g_selected_card_idx (保留上次选中的卡片)
 *   4. 不论点击还是滑动, update_displayed_border() 刷新边框
 *      - 点击: 边框亮在刚选中的卡片上
 *      - 滑动: 边框恢复到上次选中的卡片 (若可见)
 *              或滑到最近的可见卡片 (若选中卡片已移出屏幕)
 *              或第一个可见卡片 (若从未选中过)
 */

#define DEFINE_BTN_HANDLERS(name, idx)                            \
    void Smart2_##name##_custom_pressed(void)                     \
    {                                                             \
        if (!ensure_cards_ready()) return;                        \
        Smart2_t *_s = Smart2_get(&ui_manager);                   \
        if (_s->name != NULL) {                                   \
            set_all_btn_borders(0);                               \
            lv_obj_set_style_border_width(_s->name, 2, LV_PART_MAIN | LV_STATE_DEFAULT); \
        }                                                         \
        g_selected_card_idx = (idx);  /* 按下即跟踪,避免-1导致兜底亮最左卡片 */ \
        carousel_press();                                         \
    }                                                             \
    void Smart2_##name##_custom_pressing(void)                    \
    {                                                             \
        if (g_carousel.cards[0] == NULL) return;                  \
        carousel_move();                                          \
    }                                                             \
    void Smart2_##name##_custom_released(void)                    \
    {                                                             \
        if (g_carousel.cards[0] == NULL) return;                  \
        bool was_swipe = carousel_release();                      \
        if (!was_swipe) {                                         \
            if (queren_is_visible()) {                            \
                hide_queren();                                    \
                g_swiped = true;                                  \
            }                                                     \
            g_selected_card_idx = (idx);                          \
        }                                                         \
        update_displayed_border();                                \
    }

// 为10个食物按钮生成手势处理函数
DEFINE_BTN_HANDLERS(niupaikey, 0)   // 牛排
DEFINE_BTN_HANDLERS(shutiaokey, 1)  // 薯条
DEFINE_BTN_HANDLERS(jichikey, 2)    // 鸡翅
DEFINE_BTN_HANDLERS(tudoukey, 3)    // 土豆
DEFINE_BTN_HANDLERS(shucaikey, 4)   // 蔬菜
DEFINE_BTN_HANDLERS(pisakey, 5)     // 披萨
DEFINE_BTN_HANDLERS(dangaokey, 6)   // 蛋糕
DEFINE_BTN_HANDLERS(kaojikey, 7)    // 烤鸡
DEFINE_BTN_HANDLERS(jiedongkey, 8)  // 解冻
DEFINE_BTN_HANDLERS(fishkey, 9)     // 鱼

/* ============================================================
 * queren 确认弹窗 - 食物选择后的温度/时间调节
 * ============================================================ */

// 检查确认弹窗是否可见
static bool queren_is_visible(void)
{
    Smart2_t *scr = Smart2_get(&ui_manager);
    return scr->queren != NULL
        && !lv_obj_has_flag(scr->queren, LV_OBJ_FLAG_HIDDEN);
}

// 隐藏确认弹窗(弹窗 + 遮罩)
static void hide_queren(void)
{
    Smart2_t *scr = Smart2_get(&ui_manager);
    if (scr->queren != NULL) {
        lv_obj_add_flag(scr->queren, LV_OBJ_FLAG_HIDDEN);
    }
    if (scr->querenscreeen != NULL) {
        lv_obj_add_flag(scr->querenscreeen, LV_OBJ_FLAG_HIDDEN);
    }
}

// 点击弹窗外的遮罩区域 → 关闭弹窗
void Smart2_querenscreeen_custom_clicked(void)
{
    beep_pwm_short();
    hide_queren();
}

// 每种食物的默认配置
typedef struct {
    int32_t mode_lang;   // mode 标签翻译 key
    int32_t def_temp;    // 默认温度 (90-230 ℃)
    int32_t def_time;    // 默认时间 (1-60 分钟)
} food_config_t;

static const food_config_t g_food_configs[CAROUSEL_CARD_NUM] = {
    { niupaimode,   200, 10 },   // ctr1 牛排
    { shutiaomode,  200, 15 },   // ctr2 薯条
    { jichimode,    200, 18 },   // ctr3 鸡翅
    { tuodoumode,   200, 25 },   // ctr4 土豆
    { shucaimode,   180, 10 },   // ctr5 蔬菜
    { pisamode,     190,  8 },   // ctr6 披萨
    { dangaomode,   160, 30 },   // ctr7 蛋糕
    { kaoji,        200, 30 },   // ctr8 烤鸡
    { jiedong,       60, 10 },   // ctr9 解冻
    { fish,         180, 12 },   // ctr10 鱼
};

void Smart2_gotowork_custom_clicked(void)
{
    beep_pwm_short();

    Smart2_t *scr = Smart2_get(&ui_manager);
    if (scr->wendujdt == NULL || scr->shijiianjdt == NULL) return;

    g_cook_temp      = lv_slider_get_value(scr->wendujdt);
    int32_t time_min = lv_slider_get_value(scr->shijiianjdt);
    g_cook_total_sec  = time_min * 60;
    g_cook_remain_sec = time_min * 60;

    if (g_selected_card_idx >= 0 && g_selected_card_idx < 10) {
        g_cook_mode = g_food_configs[g_selected_card_idx].mode_lang;
    }
}

void Smart2_out_custom_clicked(void)
{
    beep_pwm_short();
}

// 更新温度显示标签 (百位/十位/个位)
// 两位数时百位不显示(空字符串), 避免 90 显示成 090
static void update_temp_labels(Smart2_t *scr, int32_t temp)
{
    int32_t bai = temp / 100;
    if (bai > 0) {
        lv_label_set_text(scr->Wbai, aic_get_translation(S0 + bai));
    } else {
        lv_label_set_text(scr->Wbai, "");
    }
    lv_label_set_text(scr->Wshi, aic_get_translation(S0 + ((temp / 10) % 10)));
    lv_label_set_text(scr->Wge,  aic_get_translation(S0 + (temp % 10)));
}

// 更新时间显示标签 (十位/个位)
static void update_time_labels(Smart2_t *scr, int32_t time)
{
    lv_label_set_text(scr->Tbai, aic_get_translation(S0 + (time / 10)));
    lv_label_set_text(scr->Tge,  aic_get_translation(S0 + (time % 10)));
}

// 显示确认弹窗(根据食物索引设置温度/时间)
static void show_queren(int food_idx)
{
    Smart2_t *scr = Smart2_get(&ui_manager);
    if (scr->queren == NULL || scr->querenscreeen == NULL) return;

    const food_config_t *cfg = &g_food_configs[food_idx];

    // 设置模式标签
    lv_label_set_text(scr->mode, aic_get_translation(cfg->mode_lang));

    // 温度滑块: 范围90~230, 设置默认值
    lv_slider_set_range(scr->wendujdt, 90, 230);
    lv_slider_set_value(scr->wendujdt, cfg->def_temp, LV_ANIM_OFF);
    update_temp_labels(scr, cfg->def_temp);

    // 时间滑块: 范围1~60, 设置默认值
    lv_slider_set_range(scr->shijiianjdt, 1, 60);
    lv_slider_set_value(scr->shijiianjdt, cfg->def_time, LV_ANIM_OFF);
    update_time_labels(scr, cfg->def_time);

    // 弹窗居中到 huadong 容器正中间
    lv_obj_set_pos(scr->queren,
        lv_obj_get_x(scr->huadong)
            + (lv_obj_get_width(scr->huadong)  - 300) / 2,
        lv_obj_get_y(scr->huadong)
            + (lv_obj_get_height(scr->huadong) - 219) / 2);

    // 遮罩铺满全屏,可点击关闭
    lv_obj_set_pos(scr->querenscreeen, 0, 0);
    lv_obj_set_size(scr->querenscreeen,
        lv_obj_get_width(scr->obj), lv_obj_get_height(scr->obj));
    lv_obj_add_flag(scr->querenscreeen, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(scr->querenscreeen, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(scr->queren, LV_OBJ_FLAG_HIDDEN);
}

// ---- 滑块值变化回调 ----

void Smart2_wendujdt_custom_value_changed(void)
{
    Smart2_t *scr = Smart2_get(&ui_manager);
    if (scr->wendujdt == NULL) return;
    int32_t raw = lv_slider_get_value(scr->wendujdt);
    // 5度一格: 四舍五入到最近的5的倍数
    int32_t val = ((raw + 2) / 5) * 5;
    if (val < 90) val = 90;
    if (val > 230) val = 230;
    if (val != raw) {
        lv_slider_set_value(scr->wendujdt, val, LV_ANIM_OFF);
    }
    update_temp_labels(scr, val);
}

void Smart2_shijiianjdt_custom_value_changed(void)
{
    Smart2_t *scr = Smart2_get(&ui_manager);
    if (scr->shijiianjdt == NULL) return;
    int32_t val = lv_slider_get_value(scr->shijiianjdt);
    update_time_labels(scr, val);
}

// ---- 食物卡片点击 → 弹出 queren ----
// carousel_is_swiped() 检查本次手势是否为滑动,是滑动则跳过click

#define DEFINE_CLICK_HANDLER(name, idx)                           \
    void Smart2_##name##_custom_clicked(void)                     \
    {                                                             \
        if (carousel_is_swiped()) return;  /* 滑动不处理click */  \
        beep_pwm_short();                                         \
        show_queren(idx);                                         \
    }

DEFINE_CLICK_HANDLER(niupaikey,  0)
DEFINE_CLICK_HANDLER(shutiaokey, 1)
DEFINE_CLICK_HANDLER(jichikey,   2)
DEFINE_CLICK_HANDLER(tudoukey,   3)
DEFINE_CLICK_HANDLER(shucaikey,  4)
DEFINE_CLICK_HANDLER(pisakey,    5)
DEFINE_CLICK_HANDLER(dangaokey,  6)
DEFINE_CLICK_HANDLER(kaojikey,   7)
DEFINE_CLICK_HANDLER(jiedongkey, 8)
DEFINE_CLICK_HANDLER(fishkey,    9)

/* ============================================================
 * 模块初始化与销毁
 * ============================================================ */

void carousel_init(void)
{
    memset(&g_carousel, 0, sizeof(carousel_t));  // 全部置零
    g_swiped = false;
    app_log("carousel_init: v2.1.0 bounded mode");
}

void carousel_deinit(void)
{
    if (g_carousel.anim_timer != NULL) {
        lv_timer_del(g_carousel.anim_timer);
        g_carousel.anim_timer = NULL;
    }

    memset(&g_carousel, 0, sizeof(carousel_t));
    g_swiped = false;
    app_log("carousel_deinit: ok");
}
