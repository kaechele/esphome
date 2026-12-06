from esphome.automation import parent_ref
import esphome.codegen as cg
from esphome.components import switch
import esphome.config_validation as cv
from esphome.const import ENTITY_CATEGORY_CONFIG
from esphome.types import ConfigType

from .. import (
    CONF_PROFLAME2_ID,
    DUMP,
    DUMP_TAG,
    PROFLAME2_CHILD_SCHEMA,
    REG_STATE_1,
    REG_STATE_2,
    STATE_PUBLISHER,
    VALUES,
)

CODEOWNERS = ["@kaechele"]
DEPENDENCIES = ["proflame2"]

CONF_AUX = "aux"
CONF_PILOT_LIGHT = "pilot_light"
CONF_SPLIT_FLOW = "split_flow"

# Config key: name in dump_config, and the bit of the switch
_SWITCHES = {
    CONF_AUX: ("Aux", cg.RegisterField(register=REG_STATE_2, shift=3)),
    CONF_PILOT_LIGHT: ("Pilot Light", cg.RegisterField(register=REG_STATE_1, shift=7)),
    CONF_SPLIT_FLOW: ("Split Flow", cg.RegisterField(register=REG_STATE_2, shift=7)),
}

CONFIG_SCHEMA = PROFLAME2_CHILD_SCHEMA.extend(
    {
        cv.Optional(CONF_AUX): switch.switch_schema(
            switch.ApplySwitch,
            icon="mdi:electric-switch",
            default_restore_mode="DISABLED",
        ),
        cv.Optional(CONF_PILOT_LIGHT): switch.switch_schema(
            switch.ApplySwitch,
            icon="mdi:candle",
            default_restore_mode="DISABLED",
            entity_category=ENTITY_CATEGORY_CONFIG,
        ),
        cv.Optional(CONF_SPLIT_FLOW): switch.switch_schema(
            switch.ApplySwitch,
            icon="mdi:call-split",
            default_restore_mode="DISABLED",
        ),
    }
)


async def to_code(config: ConfigType) -> None:
    hub = await cg.get_variable(config[CONF_PROFLAME2_ID])
    switches = switch.sub_switches(config, parent=hub)
    for key, (name, field) in _SWITCHES.items():
        # The switch shows the new state once the IFC reports it
        var = await switches(
            key,
            None,
            apply=f"write_field({field.register}, {field.shift}, 1, state)",
        )
        if var is None:
            continue
        STATE_PUBLISHER.add(hub, parent_ref(var).publish_state(field.is_on(VALUES)))
        DUMP.add(
            hub,
            switch.switch_ns.log_switch(
                DUMP_TAG,
                "  ",
                cg.RawExpression(f'LOG_STR_LITERAL("{name}")'),
                parent_ref(var),
            ),
        )
