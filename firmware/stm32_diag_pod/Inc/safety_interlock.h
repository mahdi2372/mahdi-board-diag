#pragma once
#include <stdint.h>
#include <stdbool.h>

// STM32G474 Safety Interlock & Watchdog Module
typedef enum {
    POD_SAFE_IDLE = 0,
    POD_COLD_TEST = 1,
    POD_HOT_ARMED = 2,
    POD_TRIPPED   = 3
} pod_safety_state_t;

void safety_init(void);
void safety_feed_watchdog(uint32_t now_ms);
void safety_tick_1ms(uint32_t now_ms);
void safety_force_estop(const char* reason);
bool safety_request_power(float volts, float current_a, float ovp_v);
pod_safety_state_t safety_get_state(void);
bool safety_estop_loop_intact(void);
