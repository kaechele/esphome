import esphome.codegen as cg
from esphome.components import uart
import esphome.config_validation as cv
from esphome.types import ConfigType

CODEOWNERS = ["@kaechele"]
DEPENDENCIES = ["uart"]
DOMAIN = "proflame2"

proflame2_ns = cg.esphome_ns.namespace("proflame2")

Proflame2 = proflame2_ns.class_("Proflame2", cg.PollingComponent, uart.UARTDevice)
Proflame2Registers = proflame2_ns.class_("Proflame2Registers")

CONF_PROFLAME2_ID = "proflame2_id"

# Index of each state register in Proflame2Registers
REG_STATE_1 = 0  # 0x17
REG_STATE_2 = 1  # 0x18

# Publishes the state registers to the entities each time they change
STATE_PUBLISHER = cg.HubFunction(
    "state",
    cg.void,
    [(Proflame2Registers.const_ref(), "values")],
    define="USE_PROFLAME2_STATE_PUBLISHER",
)
VALUES = STATE_PUBLISHER.param("values")
# The dump_config lines of the entities that are not components
DUMP = cg.HubFunction(
    "dump", cg.void, [(cg.const_char_ptr, "tag")], define="USE_PROFLAME2_DUMP"
)
DUMP_TAG = DUMP.param("tag")

CONFIG_SCHEMA = (
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(Proflame2),
        }
    )
    .extend(uart.UART_DEVICE_SCHEMA)
    .extend(cv.polling_component_schema("1s"))
)

FINAL_VALIDATE_SCHEMA = uart.final_validate_device_schema(
    DOMAIN,
    require_tx=True,
    require_rx=True,
    baud_rate=9600,
    parity="NONE",
    stop_bits=1,
)

PROFLAME2_CHILD_SCHEMA = cv.Schema(
    {
        cv.GenerateID(CONF_PROFLAME2_ID): cv.use_id(Proflame2),
    }
)


async def to_code(config: ConfigType) -> None:
    await uart.new_uart_component(config)
