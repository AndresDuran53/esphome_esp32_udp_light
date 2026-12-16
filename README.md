![GitHub release (latest SemVer)](https://img.shields.io/github/v/release/AndresDuran53/zarus-network-controller?sort=semver)
![GitHub Tag (latest SemVer)](https://img.shields.io/github/v/tag/AndresDuran53/zarus-network-controller?sort=semver)

<img width="480" src="media/iot_banner_esphome.png">

# ESP32 UDP Light Adapter

This ESPHome external component receives UDP pixel data for an addressable light.
Select one of its effects in ESPHome or Home Assistant to listen to that source:

| Effect | Protocol | Default UDP port |
| --- | --- | --- |
| WLED | WLED UDP Realtime | 21324 |
| Audio-Source | Raw RGB, e.g. LedFX | 21325 |
| Video-Source | Raw RGB, e.g. LedFX | 21326 |

## Configuration

```yaml
external_components:
  - source:
      type: git
      url: https://github.com/AndresDuran53/esphome_esp32_udp_light
    components: [esp32_udp_light]

esp32_udp_light:
  id: my_udp_adapter
  light_id: led_strip
  wled_port: 21324   # optional
  audio_port: 21325  # optional
  video_port: 21326  # optional

light:
  - platform: esp32_rmt_led_strip
    id: led_strip
    name: "Strip Lights"
    chipset: ws2811
    pin: GPIO47
    num_leds: 61
    rgb_order: GRB
    effects:
      - udp_wled:
      - udp_audio:
      - udp_video:
      - addressable_rainbow:
```

Ports must be distinct and in the range 1-65535. Effects can specify `udp_id`
when there is more than one `esp32_udp_light` component; each effect must be
attached to its component's `light_id`. Each effect also supports ESPHome's
`name` option. Only the selected effect listens, and a native ESPHome effect
can take over normally. On activation, each UDP effect clears the strip to
black before receiving new data. UDP never turns on an off light.

The WLED effect supports [UDP Realtime](https://kno.wled.ge/interfaces/udp-realtime/)
WARLS, DRGB, DRGBW and DNRGB (types 1-4), plus DNRGBW (type 5, supported by
current WLED firmware). It does not support WLED Notifier or other protocols
such as DDP. The WLED timeout is in seconds; 255 holds indefinitely
and 0 ends realtime immediately. On timeout, the light returns to its normal
solid color while the WLED effect remains selected and listens for new frames.
Partial WLED updates start from black when entering realtime.

For WLED realtime packets with pixel data, the accepted limits are:

| Type | Protocol | Header | Max. LEDs per packet | Max. packet size |
| --- | --- | ---: | ---: | ---: |
| 1 | WARLS | 2 bytes | 255 | 1022 bytes |
| 2 | DRGB | 2 bytes | 490 | 1472 bytes |
| 3 | DRGBW | 2 bytes | 367 | 1470 bytes |
| 4 | DNRGB | 4 bytes | 489 | 1471 bytes |
| 5 | DNRGBW | 4 bytes | 367 | 1472 bytes |

Packet sizes include the header and pixel data, not UDP/IP headers. DNRGB and
DNRGBW include a starting LED index, so multiple packets can address a longer
strip. A packet with timeout 0 ends realtime without processing pixel data.

Audio and video use headerless RGB byte triples starting at LED 0, with no
timeout. Short frames leave the remaining pixels unchanged. The maximum
accepted raw frame is 2046 bytes (682 RGB pixels); larger datagrams and
incomplete RGB triples are rejected. WLED frames must conform to the
documented packet sizes.

For UAL/Hyperion senders using raw RGB, select **Video-Source** and send to
`video_port` (21326 by default). WLED's Hyperion/raw RGB listener conventionally
uses port **19446**, but this component does not listen on it automatically.
If the sender requires that port, set `video_port: 19446`. Changing the port
does not change the protocol: the WLED effect expects WLED realtime headers.
The raw format must be configured on the sender; other UAL/Hyperion protocols
are not supported by Video-Source.

Each configured `esp32_udp_light` instance reserves a 2049-byte receive buffer,
even when its effect is inactive. Multiple instances therefore increase RAM
use by that amount per instance, plus other component state.

## Migration from the legacy component

Replace the old `addressable_lambda` named `UDP Effect` and its
`set_effect_active()` call with `udp_audio` or `udp_video`. The old `port`
option is accepted as an alias for `audio_port`, but cannot be used together
with it. If that port is 21324, set `wled_port` to a different unused port.
The old lambda cannot provide the effect lifecycle needed for exclusive UDP
control, so it is not automatically converted.

## Host tests

The host test uses socket and ESPHome test doubles and does not replace testing
on an ESP32:

```sh
g++ -std=c++17 -Wall -Wextra -Werror -Itests/stubs \
  -Icomponents/esp32_udp_light tests/udp_effect_test.cpp \
  components/esp32_udp_light/esp32_udp_light.cpp -o /tmp/udp_effect_test
/tmp/udp_effect_test
```

## License

This project is licensed under the MIT License.
