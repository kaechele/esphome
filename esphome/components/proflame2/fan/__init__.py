from esphome.automation import parent_ref
import esphome.codegen as cg
from esphome.components import fan
from esphome.types import ConfigType

from .. import (
    CONF_PROFLAME2_ID,
    DUMP,
    DUMP_TAG,
    PROFLAME2_CHILD_SCHEMA,
    REG_STATE_2,
    STATE_PUBLISHER,
    VALUES,
    proflame2_ns,
)

CODEOWNERS = ["@kaechele"]
DEPENDENCIES = ["proflame2"]

Proflame2Fan = proflame2_ns.class_(
    "Proflame2Fan", fan.Fan, cg.Parented.template(proflame2_ns.Proflame2)
)

# The comfort fan: 6 speeds in bits 4-6 of register 0x18
FAN_FIELD = cg.RegisterField(register=REG_STATE_2, shift=4, mask=0x07)

CONFIG_SCHEMA = fan.fan_schema(Proflame2Fan).extend(PROFLAME2_CHILD_SCHEMA)


async def to_code(config: ConfigType) -> None:
    hub = await cg.get_variable(config[CONF_PROFLAME2_ID])
    var = await fan.new_fan(config)
    cg.add(var.set_parent(hub))
    STATE_PUBLISHER.add(
        hub,
        parent_ref(var).set_speed_level(FAN_FIELD.shifted(VALUES)),
    )
    DUMP.add(hub, parent_ref(var).log_config(DUMP_TAG))
