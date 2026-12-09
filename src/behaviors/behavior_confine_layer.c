/*
 * Copyright (c) 2024 The ZMK Contributors
 *
 * SPDX-License-Identifier: MIT
 */

#define DT_DRV_COMPAT zmk_behavior_confine_layer

#include <zephyr/device.h>
#include <zephyr/logging/log.h>

#include <zmk/event_manager.h>
#include <zmk/events/layer_state_changed.h>
#include <zmk/keymap.h>

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

#if DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT)

struct behavior_confine_layer_config {
    zmk_keymap_layer_id_t confining_layer;
    zmk_keymap_layer_id_t confined_layer;
};

#define CONFINE_CFG(n)                                                                             \
    {                                                                                              \
        .confined_layer = DT_INST_PROP(n, confined_layer),                                         \
        .confining_layer = DT_INST_PROP(n, confining_layer),                                       \
    },

static const struct behavior_confine_layer_config confine_configs[] = {
    DT_INST_FOREACH_STATUS_OKAY(CONFINE_CFG)};

static int behavior_confine_layer_listener(const zmk_event_t *eh) {
    struct zmk_layer_state_changed *layer_ev = as_zmk_layer_state_changed(eh);
    if (layer_ev && !layer_ev->state) {
        for (size_t i = 0; i < ARRAY_SIZE(confine_configs); i++) {
            const struct behavior_confine_layer_config *config = &confine_configs[i];
            if (layer_ev->layer == config->confining_layer &&
                zmk_keymap_layer_active(config->confined_layer)) {
                LOG_DBG("deactivating confined layer %d", config->confined_layer);
                zmk_keymap_layer_deactivate(config->confined_layer, true);
            }
        }
    }
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(behavior_confine_layer, behavior_confine_layer_listener);
ZMK_SUBSCRIPTION(behavior_confine_layer, zmk_layer_state_changed);

#endif /* DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT) */
