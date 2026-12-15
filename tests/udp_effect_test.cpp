#include "esp32_udp_light.h"
#include "esphome/components/wifi/wifi_component.h"
#include "esphome/core/hal.h"

#include <arpa/inet.h>
#include <cassert>
#include <cstdint>
#include <sys/socket.h>
#include <unistd.h>
#include <vector>

namespace esphome {
uint32_t test_millis = 1;
namespace wifi {
WiFiComponent *global_wifi_component = nullptr;
}
}

using namespace esphome;
using namespace esphome::esp32_udp_light;

static uint16_t free_port() {
  int fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  assert(fd >= 0);
  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  assert(bind(fd, reinterpret_cast<sockaddr *>(&address), sizeof(address)) == 0);
  socklen_t len = sizeof(address);
  assert(getsockname(fd, reinterpret_cast<sockaddr *>(&address), &len) == 0);
  close(fd);
  return ntohs(address.sin_port);
}

static void send_packet(uint16_t port, const std::vector<uint8_t> &data) {
  int fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  assert(fd >= 0);
  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_port = htons(port);
  address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  assert(sendto(fd, data.data(), data.size(), 0, reinterpret_cast<sockaddr *>(&address), sizeof(address)) ==
         static_cast<ssize_t>(data.size()));
  close(fd);
}

static void test_new_effect_starts_black() {
  wifi::WiFiComponent wifi;
  wifi.connected = false;
  wifi::global_wifi_component = &wifi;
  light::AddressableLightState state;
  light::AddressableLight strip(4);
  UDPStripLightComponent parent;
  parent.set_strip(&state);
  UDPStripLightEffect audio("Audio", &parent, UDPSource::AUDIO);
  UDPStripLightEffect wled("WLED", &parent, UDPSource::WLED);
  UDPStripLightEffect video("Video", &parent, UDPSource::VIDEO);
  audio.init(&state, &strip);
  wled.init(&state, &strip);
  video.init(&state, &strip);
  const Color normal(8, 9, 10);

  for (auto *effect : {&audio, &wled, &video}) {
    strip.all() = Color(10, 20, 30, 40);
    effect->start_internal();
    const unsigned previous_shows = strip.shows;
    effect->apply(strip, normal);
    for (const auto &pixel : strip.pixels)
      assert(pixel == Color::BLACK);
    assert(strip.shows == previous_shows + 1);
    effect->apply(strip, normal);
    assert(strip.shows == previous_shows + 1);
    effect->stop();
  }

  state.current_values.on = false;
  strip.all() = Color(10, 20, 30);
  wled.start_internal();
  const unsigned previous_shows = strip.shows;
  wled.apply(strip, normal);
  assert(strip.pixels[0] == Color(10, 20, 30));
  assert(strip.shows == previous_shows);
  state.current_values.on = true;
  wled.apply(strip, normal);
  assert(strip.pixels[0] == Color::BLACK);
  assert(strip.shows == previous_shows + 1);
  wled.stop();
  wifi::global_wifi_component = nullptr;
}

int main() {
  test_new_effect_starts_black();
  wifi::WiFiComponent wifi;
  wifi::global_wifi_component = &wifi;
  light::AddressableLightState state;
  light::AddressableLight strip(4);
  UDPStripLightComponent parent;
  parent.set_strip(&state);
  uint16_t wled_port = free_port(), audio_port = free_port(), video_port = free_port();
  assert(wled_port != audio_port && wled_port != video_port && audio_port != video_port);
  parent.set_ports(wled_port, audio_port, video_port);
  UDPStripLightEffect wled("WLED", &parent, UDPSource::WLED);
  UDPStripLightEffect audio("Audio", &parent, UDPSource::AUDIO);
  UDPStripLightEffect video("Video", &parent, UDPSource::VIDEO);
  wled.init(&state, &strip);
  audio.init(&state, &strip);
  video.init(&state, &strip);
  const Color normal(8, 9, 10);

  audio.start_internal();
  audio.apply(strip, normal);
  const unsigned initial_shows = strip.shows;
  send_packet(video_port, {1, 2, 3});
  audio.apply(strip, normal);
  assert(strip.shows == initial_shows);
  send_packet(audio_port, {1, 2, 3, 4, 5, 6});
  audio.apply(strip, normal);
  assert(strip.pixels[0] == Color(1, 2, 3) && strip.pixels[1] == Color(4, 5, 6));
  unsigned shows = strip.shows;
  send_packet(audio_port, {9, 9, 9, 9});
  send_packet(audio_port, std::vector<uint8_t>(2049, 1));
  audio.apply(strip, normal);
  assert(strip.shows == shows);
  send_packet(audio_port, std::vector<uint8_t>(2046, 8));
  audio.apply(strip, normal);
  assert(strip.pixels[3] == Color(8, 8, 8));
  shows = strip.shows;

  state.current_values.on = false;
  send_packet(audio_port, {9, 9, 9});
  audio.apply(strip, normal);
  state.current_values.on = true;
  audio.apply(strip, normal);
  audio.apply(strip, normal);
  assert(strip.shows == shows);
  send_packet(audio_port, {7, 8, 9});
  audio.apply(strip, normal);
  assert(strip.pixels[0] == Color(7, 8, 9));

  wifi.connected = false;
  audio.apply(strip, normal);
  send_packet(audio_port, {9, 9, 9});
  wifi.connected = true;
  audio.apply(strip, normal);
  send_packet(audio_port, {11, 12, 13});
  audio.apply(strip, normal);
  assert(strip.pixels[0] == Color(11, 12, 13));
  audio.stop();
  assert(!strip.effect_active);

  video.start_internal();
  video.apply(strip, normal);
  for (const auto &pixel : strip.pixels)
    assert(pixel == Color::BLACK);
  send_packet(audio_port, {99, 99, 99});
  send_packet(video_port, {20, 21, 22});
  video.apply(strip, normal);
  assert(strip.pixels[0] == Color(20, 21, 22));
  test_millis += 5000;
  video.apply(strip, normal);
  assert(strip.pixels[0] == Color(20, 21, 22));
  video.stop();
  strip.pixels[0] = Color(40, 40, 40);
  send_packet(video_port, {1, 1, 1});
  assert(strip.pixels[0] == Color(40, 40, 40));

  wled.start_internal();
  wled.apply(strip, normal);
  for (const auto &pixel : strip.pixels)
    assert(pixel == Color::BLACK);
  send_packet(wled_port, {2, 1, 255, 0, 0});
  wled.apply(strip, normal);
  assert(strip.pixels[0] == Color(255, 0, 0) && strip.pixels[1] == Color::BLACK);
  send_packet(wled_port, {1, 1, 2, 1, 2, 3});
  send_packet(wled_port, {3, 1, 4, 5, 6, 7});
  send_packet(wled_port, {4, 1, 0, 3, 9, 8, 7});
  wled.apply(strip, normal);
  assert(strip.pixels[0] == Color(4, 5, 6, 7));
  assert(strip.pixels[2] == Color(1, 2, 3));
  assert(strip.pixels[3] == Color(9, 8, 7));
  send_packet(wled_port, {5, 1, 0, 1, 10, 11, 12, 13});
  wled.apply(strip, normal);
  assert(strip.pixels[1] == Color(10, 11, 12, 13));
  shows = strip.shows;
  send_packet(wled_port, {4, 1, 0, 1, 2});
  send_packet(wled_port, {0, 1, 2, 3, 4});
  send_packet(wled_port, {2, 1, 1, 2, 3, 4});
  send_packet(wled_port, {5, 1, 0, 1, 1, 2, 3});
  wled.apply(strip, normal);
  assert(strip.shows == shows);
  test_millis += 999;
  wled.apply(strip, normal);
  assert(strip.shows == shows);
  test_millis++;
  wled.apply(strip, normal);
  assert(strip.pixels[0] == normal && strip.pixels[3] == normal);
  send_packet(wled_port, {2, 255, 1, 2, 3});
  wled.apply(strip, normal);
  test_millis += 300000;
  wled.apply(strip, normal);
  assert(strip.pixels[0] == Color(1, 2, 3));
  send_packet(wled_port, {2, 0, 1, 2, 3});
  wled.apply(strip, normal);
  assert(strip.pixels[0] == normal);
  wled.stop();
  assert(!strip.effect_active);
}
