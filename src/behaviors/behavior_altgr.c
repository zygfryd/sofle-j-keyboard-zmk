/*
 * Copyright (c) 2024 The ZMK Contributors
 *
 * SPDX-License-Identifier: MIT
 */

#define DT_DRV_COMPAT zmk_behavior_altgr

#include <zephyr/device.h>
#include <zephyr/logging/log.h>
#include <drivers/behavior.h>

#include <zmk/event_manager.h>
#include <zmk/events/keycode_state_changed.h>
#include <zmk/hid.h>
#include <zmk/keys.h>
#include <zmk/behavior.h>

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

#if DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT)

#define ALTGR_MAX_ACTIVE 8

struct altgr_active_press {
    bool active;
    bool masked;
    uint32_t position;
    uint32_t keycode;
};

static struct altgr_active_press active_presses[ALTGR_MAX_ACTIVE];
static bool altgr_emitting = false;

#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)

static const struct behavior_parameter_value_metadata param1_values[] = {
    {
        .display_name = "Normal Key",
        .type = BEHAVIOR_PARAMETER_VALUE_TYPE_HID_USAGE,
    },
};

static const struct behavior_parameter_value_metadata param2_values[] = {
    {
        .display_name = "AltGr Key",
        .type = BEHAVIOR_PARAMETER_VALUE_TYPE_HID_USAGE,
    },
};

static const struct behavior_parameter_metadata_set param_metadata_set[] = {{
    .param1_values = param1_values,
    .param1_values_len = ARRAY_SIZE(param1_values),
    .param2_values = param2_values,
    .param2_values_len = ARRAY_SIZE(param2_values),
}};

static const struct behavior_parameter_metadata metadata = {
    .sets_len = ARRAY_SIZE(param_metadata_set),
    .sets = param_metadata_set,
};

#endif /* IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA) */

static bool altgr_has_masked_press(void) {
    for (int i = 0; i < ALTGR_MAX_ACTIVE; i++) {
        if (active_presses[i].active && active_presses[i].masked) {
            return true;
        }
    }
    return false;
}

static void altgr_clear_mask(void) {
    for (int i = 0; i < ALTGR_MAX_ACTIVE; i++) {
        active_presses[i].masked = false;
    }
    zmk_hid_masked_modifiers_clear();
}

static int altgr_behavior_init(const struct device *dev) {
    ARG_UNUSED(dev);
    altgr_emitting = false;
    for (int i = 0; i < ALTGR_MAX_ACTIVE; i++) {
        active_presses[i].active = false;
        active_presses[i].masked = false;
    }
    return 0;
}

static int altgr_behavior_keymap_binding_pressed(struct zmk_behavior_binding *binding,
                                                 struct zmk_behavior_binding_event event) {
    bool ralt_pressed = (zmk_hid_get_explicit_mods() & MOD_RALT) != 0;
    uint32_t keycode = ralt_pressed ? binding->param2 : binding->param1;

    int slot = -1;
    for (int i = 0; i < ALTGR_MAX_ACTIVE; i++) {
        if (active_presses[i].active && active_presses[i].position == event.position) {
            slot = i;
            break;
        }
        if (!active_presses[i].active && slot < 0) {
            slot = i;
        }
    }

    if (slot >= 0) {
        active_presses[slot].active = true;
        active_presses[slot].masked = ralt_pressed;
        active_presses[slot].position = event.position;
        active_presses[slot].keycode = keycode;
    }

    if (ralt_pressed) {
        zmk_hid_masked_modifiers_set(MOD_RALT);
    }

    altgr_emitting = true;
    int ret = raise_zmk_keycode_state_changed_from_encoded(keycode, true, event.timestamp);
    altgr_emitting = false;
    return ret;
}

static int altgr_behavior_keymap_binding_released(struct zmk_behavior_binding *binding,
                                                  struct zmk_behavior_binding_event event) {
    uint32_t keycode = binding->param1;
    bool was_masked = false;

    for (int i = 0; i < ALTGR_MAX_ACTIVE; i++) {
        if (active_presses[i].active && active_presses[i].position == event.position) {
            keycode = active_presses[i].keycode;
            was_masked = active_presses[i].masked;
            active_presses[i].active = false;
            active_presses[i].masked = false;
            break;
        }
    }

    int result = raise_zmk_keycode_state_changed_from_encoded(keycode, false, event.timestamp);

    if (was_masked && !altgr_has_masked_press()) {
        zmk_hid_masked_modifiers_clear();
    }

    return result;
}

static int altgr_behavior_listener(const zmk_event_t *eh) {
    const struct zmk_keycode_state_changed *ev = as_zmk_keycode_state_changed(eh);
    if (ev && ev->state && !altgr_emitting && !is_mod(ev->usage_page, ev->keycode) &&
        altgr_has_masked_press()) {
        altgr_clear_mask();
    }
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(altgr_behavior, altgr_behavior_listener);
ZMK_SUBSCRIPTION(altgr_behavior, zmk_keycode_state_changed);

static const struct behavior_driver_api altgr_behavior_driver_api = {
    .binding_pressed = altgr_behavior_keymap_binding_pressed,
    .binding_released = altgr_behavior_keymap_binding_released,
#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)
    .parameter_metadata = &metadata,
#endif /* IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA) */
};

#define KP_INST(n)                                                                                 \
    BEHAVIOR_DT_INST_DEFINE(n, altgr_behavior_init, NULL, NULL, NULL, POST_KERNEL,                 \
                            CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, &altgr_behavior_driver_api);

DT_INST_FOREACH_STATUS_OKAY(KP_INST)

#endif /* DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT) */
