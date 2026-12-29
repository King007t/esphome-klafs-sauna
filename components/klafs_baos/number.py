import esphome.codegen as cg
from esphome.components import number
import esphome.config_validation as cv
from esphome.const import CONF_MAX_VALUE, CONF_MIN_VALUE, CONF_STEP

from . import (
    CONF_DATAPOINT,
    CONF_STATE_DATAPOINT,
    ENTITY_SCHEMA,
    klafs_baos_ns,
    readable_datapoint,
    setup_entity,
    writable_datapoint,
)

DEPENDENCIES = ["klafs_baos"]

KlafsNumber = klafs_baos_ns.class_("KlafsNumber", number.Number, cg.Component)

CONFIG_SCHEMA = (
    number.number_schema(KlafsNumber)
    .extend(
        {
            cv.Required(CONF_DATAPOINT): writable_datapoint,
            cv.Required(CONF_STATE_DATAPOINT): readable_datapoint,
            cv.Required(CONF_MIN_VALUE): cv.float_,
            cv.Required(CONF_MAX_VALUE): cv.float_,
            cv.Optional(CONF_STEP, default=1): cv.positive_float,
        }
    )
    .extend(ENTITY_SCHEMA)
    .extend(cv.COMPONENT_SCHEMA)
)


async def to_code(config):
    var = await number.new_number(
        config,
        min_value=config[CONF_MIN_VALUE],
        max_value=config[CONF_MAX_VALUE],
        step=config[CONF_STEP],
    )
    await setup_entity(var, config)
