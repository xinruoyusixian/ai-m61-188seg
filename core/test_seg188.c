/*
 * test_seg188.c — 无硬件的算法自检（打印每次扫描哪几个脚被拉高/拉低）
 * 编译: gcc -I core core/seg188.c core/test_seg188.c -o test_seg188 && ./test_seg188
 */
#include "seg188.h"
#include <stdio.h>

/* 模拟 5 个引脚，print 三态变化 */
static void p_input(seg188_pin_t pin){ printf("  Z%d", (int)(intptr_t)pin); }
static void p_low(seg188_pin_t pin)  { printf("  L%d", (int)(intptr_t)pin); }
static void p_high(seg188_pin_t pin) { printf("  H%d", (int)(intptr_t)pin); }

static void dump(const char *label, int steps)
{
    printf("\n[%s]\n", label);
    for (int i = 0; i < steps; i++) {
        printf("step%02d:", i);
        seg188_scan_step();
        printf("\n");
    }
}

int main(void)
{
    seg188_port_t port = {
        .pin = {(void*)1,(void*)2,(void*)3,(void*)4,(void*)5},
        .set_input = p_input, .set_low = p_low, .set_high = p_high,
    };
    seg188_init(&port);

    printf("init: num=%d icon=%d bright=%d on=%d\n",
           seg188_get_number(), seg188_get_icons(),
           seg188_get_brightness(), seg188_is_on());

    dump("显示100，5个扫描状态", 5);

    seg188_set_icons(0b111);
    dump("三个图标全开", 5);

    seg188_set_number(75);
    seg188_set_brightness(50);
    dump("显示75/亮度50%（可见部分槽消隐）", 10);

    seg188_set_on(0);
    dump("熄灭（全部高阻）", 5);
    return 0;
}
