#include "esp32_udp_light.h"

#include "esphome/components/wifi/wifi_component.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"

#include <cerrno>
#include <fcntl.h>
#include <lwip/sockets.h>
#include <unistd.h>

namespace esphome {
namespace esp32_udp_light {

static const char *const TAG = "esp32_udp_light";
static constexpr uint32_t RETRY_INTERVAL_MS = 5000;
static constexpr unsigned MAX_PACKETS_PER_LOOP = 4;

void UDPStripLightComponent::dump_config() {
  ESP_LOGCONFIG(TAG, "UDP light ports: WLED=%u, audio=%u, video=%u", this->ports_[0], this->ports_[1],
                this->ports_[2]);
}

UDPStripLightEffect::~UDPStripLightEffect() { this->close_socket_(); }

void UDPStripLightEffect::start() {
  light::AddressableLightEffect::start();
  this->valid_light_ = this->state_ == this->parent_->strip();
  this->retry_pending_ = false;
  this->realtime_active_ = false;
  this->clear_on_apply_ = true;
  if (!this->valid_light_)
    ESP_LOGE(TAG, "UDP effect must be configured on the light specified by light_id");
}

void UDPStripLightEffect::warn_invalid_() {
  const uint32_t now = millis();
  if (!this->warning_logged_ || now - this->last_warning_ >= RETRY_INTERVAL_MS) {
    ESP_LOGW(TAG, "Ignoring invalid or oversized UDP packet");
    this->last_warning_ = now;
    this->warning_logged_ = true;
  }
}

void UDPStripLightEffect::stop() {
  this->close_socket_();
  this->realtime_active_ = false;
  light::AddressableLightEffect::stop();
}

void UDPStripLightEffect::close_socket_() {
  if (this->socket_fd_ >= 0) {
    close(this->socket_fd_);
    this->socket_fd_ = -1;
  }
}

void UDPStripLightEffect::open_socket_() {
  this->last_retry_ = millis();
  this->retry_pending_ = true;
  int fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  if (fd < 0) {
    ESP_LOGE(TAG, "Cannot create UDP socket: errno %d", errno);
    return;
  }

  const int flags = fcntl(fd, F_GETFL, 0);
  if (flags < 0 || fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0) {
    ESP_LOGE(TAG, "Cannot make UDP socket non-blocking: errno %d", errno);
    close(fd);
    return;
  }
  struct sockaddr_in address {};
  address.sin_family = AF_INET;
  address.sin_addr.s_addr = htonl(INADDR_ANY);
  address.sin_port = htons(this->parent_->port(this->source_));
  if (bind(fd, reinterpret_cast<struct sockaddr *>(&address), sizeof(address)) < 0) {
    ESP_LOGE(TAG, "Cannot bind UDP port %u: errno %d", this->parent_->port(this->source_), errno);
    close(fd);
    return;
  }
  this->socket_fd_ = fd;
  this->retry_pending_ = false;
  ESP_LOGI(TAG, "Listening on UDP port %u", this->parent_->port(this->source_));
}

void UDPStripLightEffect::end_realtime_(light::AddressableLight &it, const Color &current_color) {
  if (!this->realtime_active_)
    return;
  this->realtime_active_ = false;
  it.all() = current_color;
  it.schedule_show();
}

void UDPStripLightEffect::apply(light::AddressableLight &it, const Color &current_color) {
  if (!this->valid_light_)
    return;

  if (!this->parent_->strip()->current_values.is_on()) {
    this->close_socket_();
    this->retry_pending_ = false;
    this->realtime_active_ = false;
    return;
  }

  if (this->clear_on_apply_) {
    it.all() = Color::BLACK;
    it.schedule_show();
    this->clear_on_apply_ = false;
  }

  const uint32_t now = millis();
  if (this->realtime_active_ && this->timeout_ms_ != 0 && now - this->last_packet_ >= this->timeout_ms_)
    this->end_realtime_(it, current_color);

  if (!wifi::global_wifi_component || !wifi::global_wifi_component->is_connected()) {
    this->close_socket_();
    this->retry_pending_ = false;
    return;
  }
  if (this->socket_fd_ < 0) {
    if (this->retry_pending_ && now - this->last_retry_ < RETRY_INTERVAL_MS)
      return;
    this->open_socket_();
    if (this->socket_fd_ < 0)
      return;
  }

  for (unsigned i = 0; i < MAX_PACKETS_PER_LOOP; i++) {
    uint8_t *buffer = this->parent_->buffer();
    errno = 0;
    const int received = recvfrom(this->socket_fd_, buffer, UDPStripLightComponent::BUFFER_SIZE + 1, 0, nullptr, nullptr);
    if (received < 0) {
      if (errno != EWOULDBLOCK && errno != EAGAIN) {
        ESP_LOGE(TAG, "UDP receive failed: errno %d", errno);
        this->close_socket_();
        this->last_retry_ = now;
        this->retry_pending_ = true;
      }
      return;
    }
    if (received == 0 || static_cast<size_t>(received) > UDPStripLightComponent::BUFFER_SIZE) {
      this->warn_invalid_();
      continue;
    }
    if (!this->process_packet_(it, current_color, buffer, static_cast<size_t>(received)))
      this->warn_invalid_();
  }
}

bool UDPStripLightEffect::process_packet_(light::AddressableLight &it, const Color &current_color, const uint8_t *data,
                                          size_t size) {
  const size_t led_count = static_cast<size_t>(it.size());
  if (this->source_ != UDPSource::WLED) {
    if (size == 0 || size % 3 != 0)
      return false;
    for (size_t i = 0; i < size / 3 && i < led_count; i++)
      it.get(i).set(Color(data[i * 3], data[i * 3 + 1], data[i * 3 + 2]));
    it.schedule_show();
    return true;
  }

  if (size < 2 || data[0] < 1 || data[0] > 5)
    return false;
  if (data[1] == 0) {
    this->end_realtime_(it, current_color);
    return true;
  }

  const uint8_t type = data[0];
  const size_t header = type >= 4 ? 4 : 2;
  const size_t stride = type == 1 || type == 3 || type == 5 ? 4 : 3;
  const size_t max_pixels = type == 1 ? 255 : type == 2 ? 490 : type == 4 ? 489 : 367;
  if (size < header + stride || (size - header) % stride != 0 || (size - header) / stride > max_pixels)
    return false;

  if (!this->realtime_active_) {
    it.all() = Color::BLACK;
    this->realtime_active_ = true;
  }
  this->last_packet_ = millis();
  this->timeout_ms_ = data[1] == 255 ? 0 : static_cast<uint32_t>(data[1]) * 1000;

  size_t index = type >= 4 ? (static_cast<size_t>(data[2]) << 8) | data[3] : 0;
  for (size_t pos = header; pos < size; pos += stride) {
    if (type == 1)
      index = data[pos];
    if (index < led_count) {
      const size_t color_pos = pos + (type == 1 ? 1 : 0);
      const uint8_t white = type == 3 || type == 5 ? data[color_pos + 3] : 0;
      it.get(index).set(Color(data[color_pos], data[color_pos + 1], data[color_pos + 2], white));
    }
    if (type != 1)
      index++;
  }
  it.schedule_show();
  return true;
}

}  // namespace esp32_udp_light
}  // namespace esphome
