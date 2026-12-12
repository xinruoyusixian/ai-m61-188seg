/*
 * seg188.c — 充电宝「188」三位数码管驱动核心（平台无关）
 *
 * 原理：5 个 IO 通过三态(高/低/高阻)查理复用，逐段扫描。
 * 每个段由一对引脚确定：(lo 拉低作阴极, hi 拉高作阳极)，其余引脚高阻。
 * 5 个状态轮播，每状态 1ms => 200Hz，人眼视觉暂留看成完整数字。
 *
 * 引脚顺序 PIN1..PIN5。默认映射（来自实测，见 README）:
 *   PIN1=IO13, PIN2=IO10, PIN3=IO19, PIN4=IO18, PIN5=IO17
 */
#include "seg188.h"

/* ---------- 段表：19 个段，每项 = (低脚索引, 高脚索引) ----------
 * 段索引 0..15 为数字段，16..18 为图标(下/中/上) */
typedef struct { uint8_t lo, hi; } seg_pair_t;

static const seg_pair_t SEG[19] = {
    /* 个位 (PIN1 作阴极) */
    {0,1}, /* 0  B3 个位 b */
    {0,2}, /* 1  D3 个位 d */
    {0,3}, /* 2  F3 个位 f */
    {0,4}, /* 3  G3 个位 g */
    /* 个位 a (PIN2 作阴极) + 十位 */
    {1,0}, /* 4  A3 个位 a */
    {1,2}, /* 5  B2 十位 b */
    {1,3}, /* 6  D2 十位 d */
    {1,4}, /* 7  E2 十位 e */
    /* 个位 c + 十位 */
    {2,0}, /* 8  C3 个位 c */
    {2,1}, /* 9  A2 十位 a */
    {2,3}, /*10  C2 十位 c */
    {2,4}, /*11  F2 十位 f */
    /* 个位 e + 百位 + 十位 g */
    {3,0}, /*12  E3 个位 e */
    {3,1}, /*13  C1 百位 c（数字 1 右下） */
    {3,2}, /*14  B1 百位 b（数字 1 右上） */
    {3,4}, /*15  G2 十位 g */
    /* 三个图标（探测编号 #17/#18/#19） */
    {4,1}, /*16  ICON 下 = IO17低->IO10高 */
    {4,2}, /*17  ICON 中 = IO17低->IO19高 */
    {4,3}, /*18  ICON 上 = IO17低->IO18高 */
};

/* 标准 7 段码: bit0=a,1=b,2=c,3=d,4=e,5=f,6=g */
static const uint8_t DIG[10] = {
    0x3F, /* 0 */ 0x06, /* 1 */ 0x5B, /* 2 */ 0x4F, /* 3 */
    0x66, /* 4 */ 0x6D, /* 5 */ 0x7D, /* 6 */ 0x07, /* 7 */
    0x7F, /* 8 */ 0x6F, /* 9 */
};

/* 各位 a..g 对应的段索引 */
static const uint8_t SEG_GE[7]  = {4, 0, 8, 1, 12, 2, 3};   /* 个位 */
static const uint8_t SEG_SH[7]  = {9, 5, 10, 6, 7, 11, 15}; /* 十位 */
static const uint8_t SEG_BAI[2] = {14, 13};                  /* 百位：仅 b,c */

/* ---------- 状态 ---------- */
static const seg188_port_t *port;
static uint32_t seg_map;          /* 亮段位图，bit s -> SEG[s] */
static int cur_num;
static uint8_t cur_icon;
static int cur_bright;
static int cur_on;
static int state;                 /* 当前扫描状态 0..4 */
static int pwm_acc;               /* sigma-delta 调光累加器 */

/* 数值 -> 段位图 */
static void build_map(void)
{
    uint32_t m = 0;
    int n = cur_num;
    if (n < 0) n = 0;
    if (n > 999) n = 999;
    if (!cur_on) { seg_map = 0; return; }

    int bai = n / 100, shi = (n / 10) % 10, ge = n % 10;

    /* 百位：>=100 显示 1（两段） */
    if (bai > 0) {
        m |= (1U << SEG_BAI[0]);
        m |= (1U << SEG_BAI[1]);
    }
    /* 十位：有百位或十位非 0 才显示（消前导零） */
    if (bai > 0 || shi > 0) {
        uint8_t code = DIG[shi];
        for (int b = 0; b < 7; b++)
            if (code & (1U << b)) m |= (1U << SEG_SH[b]);
    }
    /* 个位：总是显示 */
    {
        uint8_t code = DIG[ge];
        for (int b = 0; b < 7; b++)
            if (code & (1U << b)) m |= (1U << SEG_GE[b]);
    }
    /* 三个图标 */
    if (cur_icon & 1) m |= (1U << 16);
    if (cur_icon & 2) m |= (1U << 17);
    if (cur_icon & 4) m |= (1U << 18);

    seg_map = m;
}

void seg188_init(const seg188_port_t *p)
{
    port = p;
    state = 0;
    pwm_acc = 0;
    cur_num = 100;
    cur_icon = 0;
    cur_bright = 100;
    cur_on = 1;
    build_map();
}

void seg188_set_number(int num)   { cur_num = num;   build_map(); }
void seg188_set_icons(uint8_t m)  { cur_icon = m;    build_map(); }
void seg188_set_on(int on)        { cur_on = !!on;   build_map(); }

void seg188_set_brightness(int percent)
{
    if (percent < 0) percent = 0;
    if (percent > 100) percent = 100;
    cur_bright = percent;
}

int      seg188_get_number(void)    { return cur_num; }
uint8_t  seg188_get_icons(void)     { return cur_icon; }
int      seg188_get_brightness(void){ return cur_bright; }
int      seg188_is_on(void)         { return cur_on; }

/*
 * 扫描一帧中的一个状态槽。
 * 亮度用 sigma-delta：每 100 次扫描里保留 bright 次驱动，其余整槽消隐，
 * 肉眼看到的就是占空比亮度。频率 200Hz，无可见闪烁。
 */
void seg188_scan_step(void)
{
    if (!port) return;

    /* 全部引脚先置高阻 —— 查理复用关键 */
    for (int i = 0; i < 5; i++)
        port->set_input(port->pin[i]);

    /* 调光：本槽是否点亮 */
    pwm_acc += cur_bright;
    int lit = 0;
    if (pwm_acc >= 100) { pwm_acc -= 100; lit = 1; }
    if (cur_bright >= 100) lit = 1;   /* 100% 恒亮 */
    if (cur_bright <= 0)   lit = 0;   /* 0% 恒灭 */
    if (!lit) { state = (state + 1) % 5; return; }

    /* 阴极：当前状态对应脚拉低 */
    port->set_low(port->pin[state]);

    /* 阳极：本状态下需亮的段，对应脚拉高 */
    for (int s = 0; s < 19; s++) {
        if ((seg_map & (1U << s)) && SEG[s].lo == state)
            port->set_high(port->pin[SEG[s].hi]);
    }

    state = (state + 1) % 5;
}
