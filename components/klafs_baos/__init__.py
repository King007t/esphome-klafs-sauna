"""KLAFS series 21 sauna controllers: emulates the KNX plug-in module (BAOS 830)."""

import esphome.codegen as cg
from esphome.components import uart
from esphome.components.binary_sensor import binary_sensor_schema, new_binary_sensor
import esphome.config_validation as cv
from esphome.const import (
    CONF_ID,
    DEVICE_CLASS_CONNECTIVITY,
    ENTITY_CATEGORY_DIAGNOSTIC,
)

CODEOWNERS = ["@King007t"]
DEPENDENCIES = ["uart"]
AUTO_LOAD = ["binary_sensor"]

klafs_baos_ns = cg.esphome_ns.namespace("klafs_baos")
KlafsBaos = klafs_baos_ns.class_("KlafsBaos", cg.Component, uart.UARTDevice)

CONF_KLAFS_BAOS_ID = "klafs_baos_id"
CONF_DATAPOINT = "datapoint"
CONF_STATE_DATAPOINT = "state_datapoint"
CONF_CONTROLLER_LINK = "controller_link"
CONF_SERVER_ITEMS = "server_items"

# Must match datapoints.h (checked by tests/run.sh)
READABLE = frozenset(
    [2, 3, 4, 5, 12, 13, 15, 16, 23, 25, 31, 33, 34, 36, 38, 42, 44, 52, 54, 62, 64, 66]
    + [101, 103, 105, 111, 113, 115, 117, 118, 121, 123, 125, 127, 129, 130]
    + [131, 133, 135, 203, 205, 207, 209, 212, 214, 216, 223, 225, 227, 229]
    + [232, 234, 236, 252, 254, 256, 301, 302]
)
WRITABLE = frozenset(
    [1, 11, 14, 21, 22, 24, 32, 35, 37, 41, 43, 51, 53, 61, 63, 65]
    + [102, 104, 112, 114, 116, 122, 124, 126, 128, 132, 134]
    + [201, 202, 204, 206, 208, 211, 213, 215, 221, 222, 224, 226, 228]
    + [231, 233, 235, 251, 253, 255, 303, 304]
)


def readable_datapoint(value):
    value = cv.positive_int(value)
    if value not in READABLE:
        raise cv.Invalid(f"{value} is not a status datapoint (manual, chapter 6, 'R')")
    return value


def writable_datapoint(value):
    value = cv.positive_int(value)
    if value == 32:
        raise cv.Invalid(
            "Datapoint 32 switches the door check off and is blocked for safety"
        )
    if value not in WRITABLE or value in (303, 304):
        raise cv.Invalid(f"{value} is not a command datapoint (manual, chapter 6, 'W')")
    return value


ENTITY_SCHEMA = cv.Schema({cv.GenerateID(CONF_KLAFS_BAOS_ID): cv.use_id(KlafsBaos)})


async def setup_entity(var, config):
    await cg.register_component(var, config)
    cg.add(var.set_hub(await cg.get_variable(config[CONF_KLAFS_BAOS_ID])))
    cg.add(var.set_datapoint(config[CONF_DATAPOINT]))
    if CONF_STATE_DATAPOINT in config:
        cg.add(var.set_state_datapoint(config[CONF_STATE_DATAPOINT]))


CONFIG_SCHEMA = (
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(KlafsBaos),
            cv.Optional(CONF_CONTROLLER_LINK): binary_sensor_schema(
                device_class=DEVICE_CLASS_CONNECTIVITY,
                entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
            ),
            # Identity values captured from an original module: {item id: [bytes]}
            cv.Optional(CONF_SERVER_ITEMS, default={}): cv.Schema(
                {cv.int_range(1, 8): cv.All([cv.hex_uint8_t], cv.Length(min=1, max=6))}
            ),
        }
    )
    .extend(uart.UART_DEVICE_SCHEMA)
    .extend(cv.COMPONENT_SCHEMA)
)

FINAL_VALIDATE_SCHEMA = uart.final_validate_device_schema(
    "klafs_baos",
    baud_rate=19200,
    data_bits=8,
    parity="EVEN",
    stop_bits=1,
    require_tx=True,
    require_rx=True,
)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    await uart.register_uart_device(var, config)
    if CONF_CONTROLLER_LINK in config:
        sens = await new_binary_sensor(config[CONF_CONTROLLER_LINK])
        cg.add(var.set_link_sensor(sens))
    for item, data in config[CONF_SERVER_ITEMS].items():
        cg.add(var.set_server_item(item, data))
