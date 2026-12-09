#include <array>
#include <cstring>
#include <string_view>

#include "mcu_strtab/strtab.hpp"

struct DemoParams {
  static constexpr std::array<std::string_view, 4> names = {{
      "SYS_ID",
      "SYS_MODE",
      "SERVO1_MIN",
      "SERVO2_MIN",
  }};
};

using DemoTable = mcu_strtab::AutoStringTable<DemoParams>;

int main() {
  const uint16_t id = DemoTable::find("SERVO2_MIN");
  if (id != 3U) {
    return 1;
  }
  std::array<char, 32> buf{};
  const size_t n = DemoTable::decode(id, buf.data(), buf.size());
  if ((n != 10U) || (std::strcmp(buf.data(), "SERVO2_MIN") != 0)) {
    return 1;
  }
  return 0;
}
