import esphome.codegen as cg
from esphome.components import climate
import esphome.config_validation as cv
from esphome.const import CONF_MAX_TEMPERATURE, CONF_MIN_TEMPERATURE

from . import CONF_KLAFS_BAOS_ID, ENTITY_SCHEMA, klafs_baos_ns

DEPENDENCIES = ["klafs_baos"]

KlafsClimate = klafs_baos_ns.class_("KlafsClimate", climate.Climate, cg.Component)

CONF_PROGRAMS = "programs"
# Name shown as preset -> first datapoint of the program block
PROGRAMS = {"Sauna": 100, "Sanarium": 110, "InfraPlus": 120, "Steam Bath": 130}


def program_list(value):
    """Accept a list or a comma separated string (substitution of the package)."""
    if isinstance(value, str):
        value = [part.strip() for part in value.split(",")]
    value = cv.All([cv.one_of(*PROGRAMS)], cv.Length(min=1))(value)
    if len(set(value)) != len(value):
        raise cv.Invalid("Each program may be listed only once")
    return value


CONFIG_SCHEMA = (
    climate.climate_schema(KlafsClimate)
    .extend(
        {
            cv.Optional(CONF_PROGRAMS, default=["Sauna"]): program_list,
            cv.Optional(CONF_MIN_TEMPERATURE, default=40): cv.float_range(20, 110),
            cv.Optional(CONF_MAX_TEMPERATURE, default=100): cv.float_range(20, 110),
        }
    )
    .extend(ENTITY_SCHEMA)
    .extend(cv.COMPONENT_SCHEMA)
)


async def to_code(config):
    var = await climate.new_climate(config)
    await cg.register_component(var, config)
    cg.add(var.set_hub(await cg.get_variable(config[CONF_KLAFS_BAOS_ID])))
    for name in config[CONF_PROGRAMS]:
        cg.add(var.add_program(name, PROGRAMS[name]))
    cg.add(
        var.set_temperature_range(
            config[CONF_MIN_TEMPERATURE], config[CONF_MAX_TEMPERATURE]
        )
    )
