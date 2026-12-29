import esphome.codegen as cg
from esphome.components import switch
import esphome.config_validation as cv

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

KlafsSwitch = klafs_baos_ns.class_("KlafsSwitch", switch.Switch, cg.Component)

CONFIG_SCHEMA = (
    switch.switch_schema(KlafsSwitch, default_restore_mode="DISABLED")
    .extend(
        {
            cv.Required(CONF_DATAPOINT): writable_datapoint,
            cv.Required(CONF_STATE_DATAPOINT): readable_datapoint,
        }
    )
    .extend(ENTITY_SCHEMA)
    .extend(cv.COMPONENT_SCHEMA)
)


async def to_code(config):
    var = await switch.new_switch(config)
    await setup_entity(var, config)
