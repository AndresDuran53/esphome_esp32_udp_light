#pragma once

namespace esphome {
namespace wifi {
class WiFiComponent {
 public:
  bool connected{true};
  bool is_connected() const { return connected; }
};
extern WiFiComponent *global_wifi_component;
}  // namespace wifi
}  // namespace esphome
