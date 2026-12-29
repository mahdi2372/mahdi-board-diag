#include "safety_interlock.h"

#define HEARTBEAT_TIMEOUT_MS 750u
#define HARD_OVP_CEILING_V   4.55f

static volatile pod_safety_state_t g_state = POD_SAFE_IDLE;
static volatile uint32_t g_last_hb_ms = 0;

// Hardware GPIO/COMP abstraction hooks (implemented in CubeMX HAL BSP)
extern void hw_disable_power_stage_isr(void);
extern void hw_engage_bleed_resistor(bool en);
extern void hw_enable_power_stage(float volts, float current_a, float ovp_v);
extern bool hw_read_estop_pin(void);

void safety_init(void) {
    hw_disable_power_stage_isr();
    hw_engage_bleed_resistor(true);
    g_state = POD_SAFE_IDLE;
    g_last_hb_ms = 0;
}

void safety_feed_watchdog(uint32_t now_ms) {
    g_last_hb_ms = now_ms;
}

void safety_tick_1ms(uint32_t now_ms) {
    if (!hw_read_estop_pin()) {
        safety_force_estop("PHYSICAL_ESTOP_OPEN");
        return;
    }
    if (g_state == POD_HOT_ARMED && (now_ms - g_last_hb_ms) > HEARTBEAT_TIMEOUT_MS) {
        safety_force_estop("USB_HEARTBEAT_TIMEOUT");
    }
}

void safety_force_estop(const char* reason) {
    (void)reason;
    hw_disable_power_stage_isr();
    hw_engage_bleed_resistor(true);
    g_state = POD_TRIPPED;
}

bool safety_request_power(float volts, float current_a, float ovp_v) {
    if (g_state == POD_TRIPPED || !hw_read_estop_pin()) {
        return false;
    }
    if (volts <= 0.0f || volts > HARD_OVP_CEILING_V || ovp_v > HARD_OVP_CEILING_V || current_a <= 0.0f) {
        return false;
    }
    hw_engage_bleed_resistor(false);
    hw_enable_power_stage(volts, current_a, ovp_v);
    g_state = POD_HOT_ARMED;
    return true;
}

pod_safety_state_t safety_get_state(void) {
    return g_state;
}

bool safety_estop_loop_intact(void) {
    return hw_read_estop_pin();
}
