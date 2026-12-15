#pragma once

#include "esphome/components/light/addressable_light_effect.h"
#include "esphome/core/component.h"

#include <cstddef>
#include <cstdint>
#include <string>

namespace esphome {
namespace esp32_udp_light {

enum class UDPSource : uint8_t { WLED, AUDIO, VIDEO };

class UDPStripLightComponent : public Component {
 public:
  void set_strip(light::AddressableLightState *strip) { this->light_strip_ = strip; }
  void set_ports(uint16_t wled, uint16_t audio, uint16_t video) {
    this->ports_[0] = wled;
    this->ports_[1] = audio;
    this->ports_[2] = video;
  }
  void dump_config() override;

  light::AddressableLightState *strip() const { return this->light_strip_; }
  uint16_t port(UDPSource source) const { return this->ports_[static_cast<uint8_t>(source)]; }
  uint8_t *buffer() { return this->buffer_; }
  static constexpr size_t BUFFER_SIZE = 2048;

 protected:
  light::AddressableLightState *light_strip_{nullptr};
  uint16_t ports_[3]{21324, 21325, 21326};
  uint8_t buffer_[BUFFER_SIZE + 1]{};
};

class UDPStripLightEffect : public light::AddressableLightEffect {
 public:
  UDPStripLightEffect(const char *name, UDPStripLightComponent *parent, UDPSource source)
      : AddressableLightEffect(name), parent_(parent), source_(source) {}
  ~UDPStripLightEffect();

  void start() override;
  void stop() override;
  void apply(light::AddressableLight &it, const Color &current_color) override;

 protected:
  void close_socket_();
  void open_socket_();
  void warn_invalid_();
  bool process_packet_(light::AddressableLight &it, const Color &current_color, const uint8_t *data, size_t size);
  void end_realtime_(light::AddressableLight &it, const Color &current_color);

  UDPStripLightComponent *parent_;
  UDPSource source_;
  int socket_fd_{-1};
  uint32_t last_retry_{0};
  uint32_t last_packet_{0};
  uint32_t timeout_ms_{0};
  uint32_t last_warning_{0};
  bool retry_pending_{false};
  bool realtime_active_{false};
  bool valid_light_{false};
  bool warning_logged_{false};
  bool clear_on_apply_{false};
};

}  // namespace esp32_udp_light
}  // namespace esphome
