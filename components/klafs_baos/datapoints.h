#pragma once
// KLAFS datapoint table, manual 50701509 (06.21), chapter 6.
#include <cstddef>
#include <cstdint>

namespace esphome {
namespace klafs_baos {

enum class Dpt : uint8_t { BOOL, DIM4, PERCENT, U8, U16, TEMP, TIME, DATE };

struct DatapointDef {
  uint16_t id;
  Dpt dpt;
  bool to_controller;  // manual column "RW": W = true (we send), R = false (controller sends)
};

static constexpr DatapointDef DATAPOINTS[] = {
    // Cabin
    {1, Dpt::BOOL, true},      {2, Dpt::BOOL, false},     {3, Dpt::BOOL, false},     {4, Dpt::BOOL, false},
    {5, Dpt::BOOL, false},     {11, Dpt::U16, true},      {12, Dpt::U16, false},     {13, Dpt::U16, false},
    {14, Dpt::TEMP, true},     {15, Dpt::TEMP, false},    {16, Dpt::TEMP, false},    {21, Dpt::BOOL, true},
    {22, Dpt::DIM4, true},     {23, Dpt::BOOL, false},    {24, Dpt::PERCENT, true},  {25, Dpt::PERCENT, false},
    {31, Dpt::U8, false},      {32, Dpt::BOOL, true},     {33, Dpt::BOOL, false},    {34, Dpt::BOOL, false},
    {35, Dpt::BOOL, true},     {36, Dpt::BOOL, false},    {37, Dpt::BOOL, true},     {38, Dpt::BOOL, false},
    {41, Dpt::BOOL, true},     {42, Dpt::BOOL, false},    {43, Dpt::PERCENT, true},  {44, Dpt::PERCENT, false},
    {51, Dpt::BOOL, true},     {52, Dpt::BOOL, false},    {53, Dpt::PERCENT, true},  {54, Dpt::PERCENT, false},
    {61, Dpt::BOOL, true},     {62, Dpt::BOOL, false},    {63, Dpt::PERCENT, true},  {64, Dpt::PERCENT, false},
    {65, Dpt::U8, true},       {66, Dpt::U8, false},
    // Sauna
    {101, Dpt::BOOL, false},   {102, Dpt::BOOL, true},    {103, Dpt::BOOL, false},   {104, Dpt::BOOL, true},
    {105, Dpt::BOOL, false},
    // Sanarium
    {111, Dpt::BOOL, false},   {112, Dpt::BOOL, true},    {113, Dpt::BOOL, false},   {114, Dpt::BOOL, true},
    {115, Dpt::BOOL, false},   {116, Dpt::PERCENT, true}, {117, Dpt::PERCENT, false}, {118, Dpt::PERCENT, false},
    // InfraPlus
    {121, Dpt::BOOL, false},   {122, Dpt::BOOL, true},    {123, Dpt::BOOL, false},   {124, Dpt::BOOL, true},
    {125, Dpt::BOOL, false},   {126, Dpt::U8, true},      {127, Dpt::U8, false},     {128, Dpt::U16, true},
    {129, Dpt::U16, false},    {130, Dpt::U16, false},
    // Steam bath
    {131, Dpt::BOOL, false},   {132, Dpt::BOOL, true},    {133, Dpt::BOOL, false},   {134, Dpt::BOOL, true},
    {135, Dpt::BOOL, false},
    // Light 1
    {201, Dpt::BOOL, true},    {202, Dpt::DIM4, true},    {203, Dpt::BOOL, false},   {204, Dpt::PERCENT, true},
    {205, Dpt::PERCENT, false}, {206, Dpt::BOOL, true},   {207, Dpt::BOOL, false},   {208, Dpt::U8, true},
    {209, Dpt::U8, false},     {211, Dpt::PERCENT, true}, {212, Dpt::PERCENT, false}, {213, Dpt::PERCENT, true},
    {214, Dpt::PERCENT, false}, {215, Dpt::PERCENT, true}, {216, Dpt::PERCENT, false},
    // Light 2
    {221, Dpt::BOOL, true},    {222, Dpt::DIM4, true},    {223, Dpt::BOOL, false},   {224, Dpt::PERCENT, true},
    {225, Dpt::PERCENT, false}, {226, Dpt::BOOL, true},   {227, Dpt::BOOL, false},   {228, Dpt::U8, true},
    {229, Dpt::U8, false},     {231, Dpt::PERCENT, true}, {232, Dpt::PERCENT, false}, {233, Dpt::PERCENT, true},
    {234, Dpt::PERCENT, false}, {235, Dpt::PERCENT, true}, {236, Dpt::PERCENT, false},
    // 230 V outputs
    {251, Dpt::BOOL, true},    {252, Dpt::BOOL, false},   {253, Dpt::BOOL, true},    {254, Dpt::BOOL, false},
    {255, Dpt::BOOL, true},    {256, Dpt::BOOL, false},
    // System
    {301, Dpt::U16, false},    {302, Dpt::U16, false},    {303, Dpt::TIME, true},    {304, Dpt::DATE, true},
};
static constexpr size_t DATAPOINT_COUNT = sizeof(DATAPOINTS) / sizeof(DATAPOINTS[0]);

static constexpr uint16_t DP_CABIN_START = 1;
static constexpr uint16_t DP_RUNNING = 2;
static constexpr uint16_t DP_START_PERMISSION = 3;
static constexpr uint16_t DP_READY = 4;
static constexpr uint16_t DP_DRYING = 5;
static constexpr uint16_t DP_TARGET_SET = 14;
static constexpr uint16_t DP_TARGET = 15;
static constexpr uint16_t DP_CURRENT = 16;
static constexpr uint16_t DP_DOOR_CHECK_SET = 32;

/// Datapoints whose value 1 switches the heater on.
constexpr bool is_start_datapoint(uint16_t id) {
  return id == DP_CABIN_START || id == 104 || id == 114 || id == 124 || id == 134;
}

constexpr uint8_t dpt_size(Dpt dpt) {
  switch (dpt) {
    case Dpt::U16:
    case Dpt::TEMP:
      return 2;
    case Dpt::TIME:
    case Dpt::DATE:
      return 3;
    default:
      return 1;
  }
}

}  // namespace klafs_baos
}  // namespace esphome
