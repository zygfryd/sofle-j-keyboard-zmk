/*
 * Copyright (c) 2024 The ZMK Contributors
 *
 * SPDX-License-Identifier: MIT
 */

#define DT_DRV_COMPAT zmk_behavior_nav

#include <string.h>
#include <zephyr/device.h>
#include <zephyr/logging/log.h>
#include <drivers/behavior.h>

#include <zmk/event_manager.h>
#include <zmk/events/keycode_state_changed.h>
#include <zmk/events/layer_state_changed.h>
#include <zmk/events/position_state_changed.h>
#include <zmk/hid.h>
#include <zmk/keys.h>
#include <zmk/keymap.h>
#include <zmk/matrix.h>
#include <zmk/behavior.h>

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

#if DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT)

static zmk_keymap_layer_id_t current_layer = 0;
static uint32_t last_modifier = 0;

#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)

static const struct behavior_parameter_value_metadata param1_values[] = {
    {
        .display_name = "Modifier",
        .type = BEHAVIOR_PARAMETER_VALUE_TYPE_HID_USAGE,
    },
};

static const struct behavior_parameter_value_metadata param2_values[] = {
    {
        .display_name = "Key",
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

static bool is_transparent_binding(const struct zmk_behavior_binding *binding) {
#if DT_HAS_COMPAT_STATUS_OKAY(zmk_behavior_transparent)
    return binding && binding->behavior_dev &&
           strcmp(binding->behavior_dev, DEVICE_DT_NAME(DT_INST(0, zmk_behavior_transparent))) == 0;
#else
    ARG_UNUSED(binding);
    return false;
#endif
}

static bool is_nav_binding_at_position(uint32_t position) {
    if (position >= ZMK_KEYMAP_LEN) {
        return false;
    }

    for (int layer_idx = ZMK_KEYMAP_LAYERS_LEN - 1; layer_idx >= 0; layer_idx--) {
        zmk_keymap_layer_id_t layer_id = zmk_keymap_layer_index_to_id(layer_idx);
        if (layer_id == ZMK_KEYMAP_LAYER_ID_INVAL || !zmk_keymap_layer_active(layer_id)) {
            continue;
        }

        const struct zmk_behavior_binding *binding =
            zmk_keymap_get_layer_binding_at_idx(layer_id, position);
        if (!binding || !binding->behavior_dev) {
            return false;
        }

        if (layer_id == current_layer) {
            return strcmp(binding->behavior_dev, DEVICE_DT_NAME(DT_DRV_INST(0))) == 0;
        }

        if (is_transparent_binding(binding)) {
            continue;
        }

        return strcmp(binding->behavior_dev, DEVICE_DT_NAME(DT_DRV_INST(0))) == 0;
    }

    return false;
}

static int nav_behavior_init(const struct device *dev) {
    ARG_UNUSED(dev);
    current_layer = 0;
    last_modifier = 0;
    return 0;
}

static int nav_behavior_keymap_binding_pressed(struct zmk_behavior_binding *binding,
                                               struct zmk_behavior_binding_event event) {
    if (!event.layer) {
        LOG_ERR("NAV behaviors can only exist on layers > 0");
        return ZMK_BEHAVIOR_OPAQUE;
    }

    current_layer = event.layer;

    uint32_t new_modifier = binding->param1;
    uint32_t keycode = binding->param2;

    uint32_t last_mod = last_modifier;
    if (new_modifier != last_mod) {
        if (last_mod != 0) {
            LOG_DBG("NAV releasing modifier 0x%02X", ZMK_HID_USAGE_ID(last_mod));
            raise_zmk_keycode_state_changed_from_encoded(last_mod, false, event.timestamp);
        }

        if (new_modifier != 0) {
            LOG_DBG("NAV pressing modifier 0x%02X", ZMK_HID_USAGE_ID(new_modifier));
            raise_zmk_keycode_state_changed_from_encoded(new_modifier, true, event.timestamp);
        }

        last_modifier = new_modifier;
    }

    return raise_zmk_keycode_state_changed_from_encoded(keycode, true, event.timestamp);
}

static int nav_behavior_keymap_binding_released(struct zmk_behavior_binding *binding,
                                                struct zmk_behavior_binding_event event) {
    if (!event.layer) {
        return ZMK_BEHAVIOR_OPAQUE;
    }

    uint32_t keycode = binding->param2;
    return raise_zmk_keycode_state_changed_from_encoded(keycode, false, event.timestamp);
}

// Event listener to release modifier when the layer is deactivated or another key is pressed
static int nav_behavior_listener(const zmk_event_t *eh) {
    struct zmk_layer_state_changed *layer_ev = as_zmk_layer_state_changed(eh);
    if (layer_ev && current_layer && layer_ev->layer == current_layer && !layer_ev->state) {
        if (last_modifier) {
            LOG_DBG("NAV releasing modifier 0x%02X after leaving layer",
                    ZMK_HID_USAGE_ID(last_modifier));
            raise_zmk_keycode_state_changed_from_encoded(last_modifier, false, layer_ev->timestamp);
            last_modifier = 0;
        }
        current_layer = 0;
    }

    struct zmk_position_state_changed *position_ev = as_zmk_position_state_changed(eh);
    if (position_ev && position_ev->state && current_layer && last_modifier) {
        if (!is_nav_binding_at_position(position_ev->position)) {
            LOG_DBG("NAV releasing modifier 0x%02X before other behavior",
                    ZMK_HID_USAGE_ID(last_modifier));
            raise_zmk_keycode_state_changed_from_encoded(last_modifier, false,
                                                         position_ev->timestamp);
            last_modifier = 0;
        }
    }

    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(nav_behavior, nav_behavior_listener);
ZMK_SUBSCRIPTION(nav_behavior, zmk_layer_state_changed);
ZMK_SUBSCRIPTION(nav_behavior, zmk_position_state_changed);

static const struct behavior_driver_api nav_behavior_driver_api = {
    .binding_pressed = nav_behavior_keymap_binding_pressed,
    .binding_released = nav_behavior_keymap_binding_released,
#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)
    .parameter_metadata = &metadata,
#endif /* IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA) */
};

BEHAVIOR_DT_INST_DEFINE(0, nav_behavior_init, NULL, NULL, NULL, POST_KERNEL,
                        CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, &nav_behavior_driver_api);

#endif /* DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT) */
