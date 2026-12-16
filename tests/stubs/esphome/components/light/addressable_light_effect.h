#pragma once

#include "esphome/core/component.h"

#include <cstdint>
#include <vector>

namespace esphome {
struct Color {
  uint8_t r, g, b, w;
  constexpr Color(uint8_t r = 0, uint8_t g = 0, uint8_t b = 0, uint8_t w = 0) : r(r), g(g), b(b), w(w) {}
  bool operator==(const Color &other) const {
    return r == other.r && g == other.g && b == other.b && w == other.w;
  }
  static const Color BLACK;
};
inline constexpr Color Color::BLACK{};

namespace light {
struct Values {
  bool on{true};
  bool is_on() const { return on; }
};
class AddressableLightState {
 public:
  Values current_values;
};
class AddressableLight {
 public:
  explicit AddressableLight(int size) : pixels(size) {}
  struct Pixel {
    Color &color;
    void set(Color value) { color = value; }
  };
  struct All {
    std::vector<Color> &pixels;
    void operator=(Color color) {
      for (auto &pixel : pixels)
        pixel = color;
    }
  };
  int32_t size() const { return pixels.size(); }
  Pixel get(int32_t index) { return {pixels.at(index)}; }
  All all() { return {pixels}; }
  void schedule_show() { shows++; }
  std::vector<Color> pixels;
  unsigned shows{0};
  bool effect_active{false};
};
class AddressableLightEffect {
 public:
  explicit AddressableLightEffect(const char *) {}
  virtual void start() {}
  virtual void stop() { light_->effect_active = false; }
  virtual void apply(AddressableLight &, const Color &) = 0;
  void init(AddressableLightState *state, AddressableLight *light) {
    state_ = state;
    light_ = light;
  }
  void start_internal() {
    light_->effect_active = true;
    start();
  }

 protected:
  AddressableLightState *state_{nullptr};
  AddressableLight *light_{nullptr};
};
}  // namespace light
}  // namespace esphome
