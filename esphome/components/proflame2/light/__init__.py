from esphome.automation import parent_ref
import esphome.codegen as cg
from esphome.components import light
import esphome.config_validation as cv
from esphome.const import CONF_DEFAULT_TRANSITION_LENGTH, CONF_GAMMA_CORRECT, CONF_LIGHT
from esphome.types import ConfigType

from .. import (
    CONF_PROFLAME2_ID,
    PROFLAME2_CHILD_SCHEMA,
    REG_STATE_1,
    REG_STATE_2,
    STATE_PUBLISHER,
    VALUES,
    proflame2_ns,
)

CODEOWNERS = ["@kaechele"]
DEPENDENCIES = ["proflame2"]

Proflame2Light = proflame2_ns.class_(
    "Proflame2Light", light.LightOutput, cg.Parented.template(proflame2_ns.Proflame2)
)

CONF_FLAME = "flame"

# The 6 levels of the night light and of the flame height
_FIELDS = {
    CONF_LIGHT: cg.RegisterField(register=REG_STATE_1, shift=4, mask=0x07),
    CONF_FLAME: cg.RegisterField(register=REG_STATE_2, shift=0, mask=0x07),
}

# Each brightness maps to one of the 6 levels, so a curve or a fade would only skip levels
_LEVEL_DEFAULTS = {
    cv.Optional(CONF_GAMMA_CORRECT, default=1.0): cv.positive_float,
    cv.Optional(
        CONF_DEFAULT_TRANSITION_LENGTH, default="0s"
    ): cv.positive_time_period_milliseconds,
}


def _validate_levels(config: ConfigType) -> ConfigType:
    if config[CONF_GAMMA_CORRECT] != 1.0:
        raise cv.Invalid("This light only supports 1.0", path=[CONF_GAMMA_CORRECT])
    if config[CONF_DEFAULT_TRANSITION_LENGTH].total_milliseconds != 0:
        raise cv.Invalid(
            "This light only supports 0s", path=[CONF_DEFAULT_TRANSITION_LENGTH]
        )
    return config


def _level_light_schema(**kwargs: str) -> cv.Schema:
    return cv.All(
        light.light_schema(
            Proflame2Light, light.LightType.BRIGHTNESS_ONLY, **kwargs
        ).extend(_LEVEL_DEFAULTS),
        _validate_levels,
    )


CONFIG_SCHEMA = PROFLAME2_CHILD_SCHEMA.extend(
    {
        cv.Optional(CONF_LIGHT): _level_light_schema(),
        cv.Optional(CONF_FLAME): _level_light_schema(icon="mdi:fireplace"),
    }
)


async def to_code(config: ConfigType) -> None:
    hub = await cg.get_variable(config[CONF_PROFLAME2_ID])
    for key, field in _FIELDS.items():
        if (conf := config.get(key)) is None:
            continue
        var = await light.new_light(conf, field.register, field.shift)
        cg.add(var.set_parent(hub))
        STATE_PUBLISHER.add(
            hub,
            parent_ref(var).set_level(field.shifted(VALUES)),
        )
