import esphome.codegen as cg
from esphome.components import sensor
import esphome.config_validation as cv

from . import (
    CONF_DATAPOINT,
    ENTITY_SCHEMA,
    klafs_baos_ns,
    readable_datapoint,
    setup_entity,
)

DEPENDENCIES = ["klafs_baos"]

KlafsSensor = klafs_baos_ns.class_("KlafsSensor", sensor.Sensor, cg.Component)

CONFIG_SCHEMA = (
    sensor.sensor_schema(KlafsSensor, accuracy_decimals=0)
    .extend({cv.Required(CONF_DATAPOINT): readable_datapoint})
    .extend(ENTITY_SCHEMA)
    .extend(cv.COMPONENT_SCHEMA)
)


async def to_code(config):
    var = await sensor.new_sensor(config)
    await setup_entity(var, config)
