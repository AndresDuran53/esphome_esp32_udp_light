import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components.light import AddressableLightState
from esphome.components.light.effects import register_addressable_effect
from esphome.components.light.types import AddressableLightEffect
from esphome.const import CONF_ID, CONF_LIGHT_ID, CONF_NAME, CONF_PORT

DEPENDENCIES = ["wifi", "network"]
AUTO_LOAD = ["light"]

CONF_UDP_ID = "udp_id"
CONF_WLED_PORT = "wled_port"
CONF_AUDIO_PORT = "audio_port"
CONF_VIDEO_PORT = "video_port"

esp32_udp_light_ns = cg.esphome_ns.namespace("esp32_udp_light")
UDPStripLightComponent = esp32_udp_light_ns.class_("UDPStripLightComponent", cg.Component)
UDPStripLightEffect = esp32_udp_light_ns.class_("UDPStripLightEffect", AddressableLightEffect)
UDPSource = esp32_udp_light_ns.enum("UDPSource", is_class=True)


def validate_ports(config):
    audio_port = config.get(CONF_PORT, config.get(CONF_AUDIO_PORT, 21325))
    ports = (config[CONF_WLED_PORT], audio_port, config[CONF_VIDEO_PORT])
    if len(set(ports)) != len(ports):
        raise cv.Invalid("WLED, audio, and video ports must be different")
    config[CONF_AUDIO_PORT] = audio_port
    return config


CONFIG_SCHEMA = cv.All(
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(UDPStripLightComponent),
            cv.Required(CONF_LIGHT_ID): cv.use_id(AddressableLightState),
            cv.Optional(CONF_PORT): cv.int_range(min=1, max=65535),
            cv.Optional(CONF_WLED_PORT, default=21324): cv.int_range(min=1, max=65535),
            cv.Optional(CONF_AUDIO_PORT): cv.int_range(min=1, max=65535),
            cv.Optional(CONF_VIDEO_PORT, default=21326): cv.int_range(min=1, max=65535),
        }
    ).extend(cv.COMPONENT_SCHEMA),
    cv.has_at_most_one_key(CONF_PORT, CONF_AUDIO_PORT),
    validate_ports,
)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    light_state = await cg.get_variable(config[CONF_LIGHT_ID])
    cg.add(var.set_strip(light_state))
    cg.add(var.set_ports(config[CONF_WLED_PORT], config[CONF_AUDIO_PORT], config[CONF_VIDEO_PORT]))


EFFECT_SCHEMA = {cv.GenerateID(CONF_UDP_ID): cv.use_id(UDPStripLightComponent)}


@register_addressable_effect("udp_wled", UDPStripLightEffect, "WLED", EFFECT_SCHEMA)
async def wled_effect_to_code(config, effect_id):
    parent = await cg.get_variable(config[CONF_UDP_ID])
    return cg.new_Pvariable(effect_id, config[CONF_NAME], parent, UDPSource.WLED)


@register_addressable_effect("udp_audio", UDPStripLightEffect, "Audio-Source", EFFECT_SCHEMA)
async def audio_effect_to_code(config, effect_id):
    parent = await cg.get_variable(config[CONF_UDP_ID])
    return cg.new_Pvariable(effect_id, config[CONF_NAME], parent, UDPSource.AUDIO)


@register_addressable_effect("udp_video", UDPStripLightEffect, "Video-Source", EFFECT_SCHEMA)
async def video_effect_to_code(config, effect_id):
    parent = await cg.get_variable(config[CONF_UDP_ID])
    return cg.new_Pvariable(effect_id, config[CONF_NAME], parent, UDPSource.VIDEO)
