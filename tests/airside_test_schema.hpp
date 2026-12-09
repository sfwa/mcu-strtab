#ifndef MCU_STRTAB_TESTS_AIRSIDE_TEST_SCHEMA_HPP
#define MCU_STRTAB_TESTS_AIRSIDE_TEST_SCHEMA_HPP

// Realistic 220-parameter flight-controller schema (9 subsystem groups) plus an
// extra 44-parameter navigation group (total 264 > 255 for 16-bit ID tests).

#include <array>
#include <string_view>

namespace test_schema {

struct SysParamSchema {
  static constexpr std::array<std::string_view, 5> names = {{
      "mav_sysid",
      "board_rot",
      "veh_type",
      "motor_count",
      "surface_count",
  }};
};

struct SupParamSchema {
  static constexpr std::array<std::string_view, 18> names = {{
      "arm_check",
      "arm_rc_ch",
      "mode_rc_ch",
      "kill_rc_ch",
      "arm_air_disarm",
      "disarm_delay_s",
      "arm_max_tilt",
      "batt_low_v",
      "batt_crit_v",
      "fence_enable",
      "fence_radius_m",
      "fence_alt_m",
      "fs_gnss_act",
      "fs_baro_act",
      "fs_aspd_act",
      "fs_mag_act",
      "fs_temp_act",
      "fs_sens_ms",
  }};
};

struct ActParamSchema {
  static constexpr std::array<std::string_view, 48> names = {{
      "MOT_SP_MODE", "MOT_MAX_RPM", "MOT_MAX_THRUST", "MOT_MAX_TORQUE",
      "SRF_SP_MODE", "SRF_MAX_DEG", "MOT1_OUT",       "MOT2_OUT",
      "MOT3_OUT",    "MOT4_OUT",    "MOT5_OUT",       "MOT6_OUT",
      "MOT7_OUT",    "MOT8_OUT",    "MOT1_MODE",      "MOT2_MODE",
      "MOT3_MODE",   "MOT4_MODE",   "MOT5_MODE",      "MOT6_MODE",
      "MOT7_MODE",   "MOT8_MODE",   "MOT1_TLM",       "MOT2_TLM",
      "MOT3_TLM",    "MOT4_TLM",    "MOT5_TLM",       "MOT6_TLM",
      "MOT7_TLM",    "MOT8_TLM",    "SRF1_OUT",       "SRF2_OUT",
      "SRF3_OUT",    "SRF4_OUT",    "SRF5_OUT",       "SRF6_OUT",
      "SRF1_MODE",   "SRF2_MODE",   "SRF3_MODE",      "SRF4_MODE",
      "SRF5_MODE",   "SRF6_MODE",   "SRF1_TLM",       "SRF2_TLM",
      "SRF3_TLM",    "SRF4_TLM",    "SRF5_TLM",       "SRF6_TLM",
  }};
};

struct ServoParamSchema {
  static constexpr std::array<std::string_view, 77> names = {{
      "SERVO_PIN_MASK",   "SERVO_BLH_MASK",  "SERVO_BLH_OTYPE",
      "SERVO_BLH_BDMASK", "SERVO_BLH_POLES", "SERVO_RATE",
      "SERVO_DSHOT_ZERO", "SERVO_DSHOT_ONE", "SERVO_DIS_MODE",
      "SERVO1_FUNCTION",  "SERVO2_FUNCTION", "SERVO3_FUNCTION",
      "SERVO4_FUNCTION",  "SERVO5_FUNCTION", "SERVO6_FUNCTION",
      "SERVO7_FUNCTION",  "SERVO8_FUNCTION", "SERVO1_MIN",
      "SERVO2_MIN",       "SERVO3_MIN",      "SERVO4_MIN",
      "SERVO5_MIN",       "SERVO6_MIN",      "SERVO7_MIN",
      "SERVO8_MIN",       "SERVO1_TRIM",     "SERVO2_TRIM",
      "SERVO3_TRIM",      "SERVO4_TRIM",     "SERVO5_TRIM",
      "SERVO6_TRIM",      "SERVO7_TRIM",     "SERVO8_TRIM",
      "SERVO1_MAX",       "SERVO2_MAX",      "SERVO3_MAX",
      "SERVO4_MAX",       "SERVO5_MAX",      "SERVO6_MAX",
      "SERVO7_MAX",       "SERVO8_MAX",      "SERVO1_REVERSED",
      "SERVO2_REVERSED",  "SERVO3_REVERSED", "SERVO4_REVERSED",
      "SERVO5_REVERSED",  "SERVO6_REVERSED", "SERVO7_REVERSED",
      "SERVO8_REVERSED",  "SERVO1_SCALE",    "SERVO2_SCALE",
      "SERVO3_SCALE",     "SERVO4_SCALE",    "SERVO5_SCALE",
      "SERVO6_SCALE",     "SERVO7_SCALE",    "SERVO8_SCALE",
      "SERVO1_SLEW",      "SERVO2_SLEW",     "SERVO3_SLEW",
      "SERVO4_SLEW",      "SERVO5_SLEW",     "SERVO6_SLEW",
      "SERVO7_SLEW",      "SERVO8_SLEW",     "OUTB1_PROTO",
      "OUTB2_PROTO",      "OUTB1_PORT",      "OUTB2_PORT",
      "OUTB1_MASK",       "OUTB2_MASK",      "OUTB1_OFFSET",
      "OUTB2_OFFSET",     "OUTB1_RATE",      "OUTB2_RATE",
      "OUTB1_OPTS",       "OUTB2_OPTS",
  }};
};

struct CtlParamSchema {
  static constexpr std::array<std::string_view, 14> names = {{
      "CTL_MASS_KG",
      "CTL_DIAM_M",
      "CTL_MAX_THR_N",
      "CTL_GYRO_LPF",
      "CTL_INDI_HZ",
      "CTL_IDLE_DUTY",
      "CTL_YAW_DIR",
      "CTL_ID_MODE",
      "CTL_ID_G_R",
      "CTL_ID_G_P",
      "CTL_ID_G_Y",
      "CTL_ID_YAWK",
      "CTL_ID_STATE",
      "CTL_ID_SIG",
  }};
};

struct PlnParamSchema {
  static constexpr std::array<std::string_view, 42> names = {{
      "PLN_WING_SPAN_M", "PLN_WING_CHORD_M", "PLN_ENV_MRGN",
      "PLN_THR_MRGN",    "PLN_SOFT_MRGN",    "PLN_WIND_H_MPS",
      "PLN_WIND_V_MPS",  "PLN_DENS_MRGN",    "PLN_CONT_H_M",
      "PLN_CONT_V_M",    "PLN_CRUISE_MPS",   "PLN_MAX_TAS_MPS",
      "PLN_MAX_PWR_W",   "PLN_MIN_MTHR_N",   "PLN_INERTIA_XY",
      "PLN_INERTIA_Z",   "PLN_YAW_TRQ_PN",   "PLN_HOV_PWR_W",
      "PLN_LIN_DRAG",    "PLN_MAX_TILT",     "PLN_MAX_ACCEL",
      "PLN_MAX_CLIMB",   "PLN_DESC_VRS",     "PLN_DESC_FWD",
      "PLN_VRS_EXIT",    "PLN_MAX_YAW_R",    "PLN_MAX_BODY_R",
      "PLN_MOTOR_TAU",   "PLN_THR_STEP_F",   "PLN_PROP_PITCH",
      "PLN_STALL_MPS",   "PLN_INV_STALL",    "PLN_MAX_LOAD_G",
      "PLN_MIN_LOAD_G",  "PLN_SIDE_LOAD_G",  "PLN_MAX_BANK",
      "PLN_MAX_PITCH",   "PLN_MAX_ROLL_R",   "PLN_MAX_PITCH_R",
      "PLN_LOAD_RATE",   "PLN_CD0",          "PLN_IND_DRAG_K",
  }};
};

struct CanParamSchema {
  static constexpr std::array<std::string_view, 11> names = {{
      "role_allocator",
      "role_ahrs",
      "role_stabilizer",
      "can_node_id",
      "can_bitrate",
      "alloc_node_id",
      "pub_rate_hz",
      "pub_ahrs",
      "pub_mag",
      "pub_raw_imu",
      "ctrl_rate_hz",
  }};
};

struct LogParamSchema {
  static constexpr std::array<std::string_view, 3> names = {{
      "log_arm",
      "log_imu_dec",
      "log_ctrl_hz",
  }};
};

struct HitlParamSchema {
  static constexpr std::array<std::string_view, 2> names = {{
      "hitl_mode",
      "hitl_live_out",
  }};
};

// Extra 44 parameters to push total count to 264 (> 255 -> uint16_t IDs).
struct NavExtraParamSchema {
  static constexpr std::array<std::string_view, 44> names = {{
      "NAV_EKF_ACC_NOISE",  "NAV_EKF_GYR_NOISE",  "NAV_EKF_MAG_NOISE",
      "NAV_EKF_BARO_NOISE", "NAV_EKF_GNSS_POS_N", "NAV_EKF_GNSS_VEL_N",
      "NAV_EKF_ASPD_NOISE", "NAV_EKF_FLOW_NOISE", "NAV_EKF_RNG_NOISE",
      "NAV_EKF_BIAS_ACC_X", "NAV_EKF_BIAS_ACC_Y", "NAV_EKF_BIAS_ACC_Z",
      "NAV_EKF_BIAS_GYR_X", "NAV_EKF_BIAS_GYR_Y", "NAV_EKF_BIAS_GYR_Z",
      "NAV_EKF_BIAS_MAG_X", "NAV_EKF_BIAS_MAG_Y", "NAV_EKF_BIAS_MAG_Z",
      "NAV_EKF_GATE_POS",   "NAV_EKF_GATE_VEL",   "NAV_EKF_GATE_MAG",
      "NAV_EKF_GATE_BARO",  "NAV_EKF_GATE_ASPD",  "NAV_EKF_GATE_RNG",
      "NAV_GNSS1_OFF_X",    "NAV_GNSS1_OFF_Y",    "NAV_GNSS1_OFF_Z",
      "NAV_GNSS2_OFF_X",    "NAV_GNSS2_OFF_Y",    "NAV_GNSS2_OFF_Z",
      "NAV_IMU1_OFF_X",     "NAV_IMU1_OFF_Y",     "NAV_IMU1_OFF_Z",
      "NAV_IMU2_OFF_X",     "NAV_IMU2_OFF_Y",     "NAV_IMU2_OFF_Z",
      "NAV_MAG1_OFF_X",     "NAV_MAG1_OFF_Y",     "NAV_MAG1_OFF_Z",
      "NAV_MAG2_OFF_X",     "NAV_MAG2_OFF_Y",     "NAV_MAG2_OFF_Z",
      "NAV_HOME_LAT_E7",    "NAV_HOME_LON_E7",
  }};
};

}  // namespace test_schema

#endif
