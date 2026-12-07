#pragma once

#define PARAM(MODULE, NAME) param_global_id(bbxplug::MODULE_##MODULE, NAME)
#define CPARAM(MODULE, NAME) BBXPLUG_CTLPARAM(MODULE, NAME)
#define SPARAM(TYPE, NAME)                                                     \
    param_global_id(bbxplug::MODULE_SYNTH, BBXS_##TYPE##_PARAM_##NAME)
#define FXPARAM(EFFECT, NAME) BBXPLUG_FXPARAM(EFFECT, NAME)
#define GSPARAM(NAME) BBXPLUG_GSYNPARAM(NAME)
#define IS_EFFECT_ENABLED(NAME)                                                \
    (control->get_param(CPARAM(EFFECT, ENABLE_##NAME)) != 0)
