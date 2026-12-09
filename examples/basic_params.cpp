// Minimal usage example for sfwa/mcu-strtab.

#include <array>
#include <cstdio>
#include <string_view>

#include "mcu_strtab/strtab.hpp"

struct ImuParams {
  static constexpr std::array<std::string_view, 6> names = {{
      "IMU_ACC_BIAS_X",
      "IMU_ACC_BIAS_Y",
      "IMU_ACC_BIAS_Z",
      "IMU_GYR_BIAS_X",
      "IMU_GYR_BIAS_Y",
      "IMU_GYR_BIAS_Z",
  }};
};

struct ServoParams {
  static constexpr std::array<std::string_view, 8> names = {{
      "SERVO1_MIN",
      "SERVO2_MIN",
      "SERVO3_MIN",
      "SERVO4_MIN",
      "SERVO1_MAX",
      "SERVO2_MAX",
      "SERVO3_MAX",
      "SERVO4_MAX",
  }};
};

using ParamTable = mcu_strtab::AutoStringTable<ImuParams, ServoParams>;

int main() {
  const uint16_t id = ParamTable::find("SERVO3_MIN");
  std::array<char, 32> decoded{};
  const size_t len = ParamTable::decode(id, decoded.data(), decoded.size());

  std::printf(
      "Resolved encoding=%u lookup=%u count=%u rodata=%zu B (raw=%zu B)\n",
      static_cast<unsigned>(ParamTable::kEncoding),
      static_cast<unsigned>(ParamTable::kLookup),
      static_cast<unsigned>(ParamTable::kCount), ParamTable::kRodataBytes,
      ParamTable::kRawRodataBytes);
  std::printf(
      "Lookup 'SERVO3_MIN' -> id=%u (group_offset=%u), decoded='%s' (%zu B)\n",
      static_cast<unsigned>(id),
      static_cast<unsigned>(ParamTable::group_offset<ServoParams>()),
      decoded.data(), len);
  return (id ==
          static_cast<uint16_t>(ParamTable::group_offset<ServoParams>() + 2U))
             ? 0
             : 1;
}
