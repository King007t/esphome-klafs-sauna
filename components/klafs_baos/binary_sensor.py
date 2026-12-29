import esphome.codegen as cg
from esphome.components import binary_sensor
import esphome.config_validation as cv

from . import (
    CONF_DATAPOINT,
    ENTITY_SCHEMA,
    klafs_baos_ns,
    readable_datapoint,
    setup_entity,
)

DEPENDENCIES = ["klafs_baos"]

KlafsBinarySensor = klafs_baos_ns.class_(
    "KlafsBinarySensor", binary_sensor.BinarySensor, cg.Component
)

CONFIG_SCHEMA = (
    binary_sensor.binary_sensor_schema(KlafsBinarySensor)
    .extend({cv.Required(CONF_DATAPOINT): readable_datapoint})
    .extend(ENTITY_SCHEMA)
    .extend(cv.COMPONENT_SCHEMA)
)


async def to_code(config):
    var = await binary_sensor.new_binary_sensor(config)
    await setup_entity(var, config)
