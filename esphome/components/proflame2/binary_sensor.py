import esphome.codegen as cg
from esphome.components import binary_sensor
import esphome.config_validation as cv
from esphome.const import ENTITY_CATEGORY_DIAGNOSTIC
from esphome.types import ConfigType

from . import CONF_PROFLAME2_ID, PROFLAME2_CHILD_SCHEMA

CODEOWNERS = ["@kaechele"]
DEPENDENCIES = ["proflame2"]

CONF_CONTROL_STATE = "control_state"

CONFIG_SCHEMA = PROFLAME2_CHILD_SCHEMA.extend(
    {
        cv.Optional(CONF_CONTROL_STATE): binary_sensor.binary_sensor_schema(
            entity_category=ENTITY_CATEGORY_DIAGNOSTIC
        ),
    }
)


async def to_code(config: ConfigType) -> None:
    hub = await cg.get_variable(config[CONF_PROFLAME2_ID])
    sensors = binary_sensor.sub_binary_sensors(config)
    await sensors(CONF_CONTROL_STATE, hub.set_control_state_binary_sensor)
