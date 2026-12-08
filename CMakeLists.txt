if ((NOT CONFIG_ZMK_SPLIT) OR CONFIG_ZMK_SPLIT_ROLE_CENTRAL)
  target_sources_ifdef(CONFIG_ZMK_BEHAVIOR_ALTGR app PRIVATE src/behaviors/behavior_altgr.c)
  target_sources_ifdef(CONFIG_ZMK_BEHAVIOR_CONFINE_LAYER app PRIVATE src/behaviors/behavior_confine_layer.c)
endif()
