#pragma once
// Stand-in for ESPHome's network util. Implemented by the application
// (see src/net_wifi.cpp) and reports whether Wi-Fi has an IP address.
namespace esphome {
namespace network {
bool is_connected();
} // namespace network
} // namespace esphome
