// The DualSense trigger effects and the HID report they are packed into
// (gameinput/trigger.h): the 3-bit zone packing, the title's effect kinds,
// the vibration and the resolve against what was sent, and the report bytes
// of both transports.
#include <array>
#include <initializer_list>
#include <limits>
#include <optional>
#include <vector>

#include "check.h"
#include "larp/hle/modules/gameinput/notch.h"
#include "larp/hle/modules/gameinput/trigger.h"

using namespace larp;
namespace gi = larp::hle::gameinput;

namespace {

gi::TriggerEffect effect_of(std::initializer_list<u8> bytes) {
  gi::TriggerEffect effect{};
  usize i = 0;
  for (const u8 b : bytes) effect[i++] = b;
  return effect;
}

}  // namespace

TEST(gameinput_trigger_encode_multi_position) {
  const std::array<u8, 10> strengths{1, 2, 3, 4, 5, 6, 7, 8, 0, 0};
  CHECK(gi::encode_multi_position(0x21, strengths, 0) ==
        effect_of({0x21, 0xFF, 0x00, 0x88, 0xC6, 0xFA, 0x00, 0x00, 0x00, 0x00, 0x00}));
  CHECK(gi::encode_multi_position(0x21, std::array<u8, 10>{}, 0) == gi::kEffectOff);
  std::array<u8, 10> loud{};
  loud.fill(200);
  CHECK(gi::encode_multi_position(0x21, loud, 9) ==
        effect_of({0x21, 0xFF, 0x03, 0xFF, 0xFF, 0xFF, 0x3F, 0x00, 0x00, 0x09, 0x00}));
}

TEST(gameinput_trigger_decode) {
  std::array<u8, 16> values{};
  values[0] = 2;
  values[1] = 5;
  CHECK(gi::decode_trigger_effect(3, values) ==
        effect_of({0x21, 0xFC, 0x03, 0x00, 0x49, 0x92, 0x24, 0x00, 0x00, 0x00, 0x00}));
  values = {0x00, 0x00, 0x7B, 0x01};
  CHECK(gi::decode_trigger_effect(3, values) == gi::kEffectOff);
  values = {};
  values[0] = 3;
  values[1] = 5;
  values[2] = 6;
  CHECK(gi::decode_trigger_effect(4, values) ==
        effect_of({0x25, 0x28, 0x00, 0x05, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}));
  values = {};
  values[0] = 4;
  values[1] = 3;
  values[2] = 40;
  CHECK(gi::decode_trigger_effect(5, values) ==
        effect_of({0x26, 0xF0, 0x03, 0x00, 0x20, 0x49, 0x12, 0x00, 0x00, 0x28, 0x00}));
  values = {};
  const std::array<u8, 10> zones{1, 2, 3, 4, 5, 6, 7, 8, 9, 8};
  for (usize i = 0; i < zones.size(); ++i) values[i] = zones[i];
  CHECK(gi::decode_trigger_effect(7, values) ==
        effect_of({0x21, 0xFF, 0x03, 0x88, 0xC6, 0xFA, 0x3F, 0x00, 0x00, 0x00, 0x00}));
  values = {};
  values[1] = 9;
  values[3] = 9;
  CHECK(gi::decode_trigger_effect(8, values) ==
        effect_of({0x21, 0xFE, 0x03, 0x40, 0x34, 0xD6, 0x3F, 0x00, 0x00, 0x00, 0x00}));
  values = {};
  values[0] = 30;
  for (usize i = 0; i < zones.size(); ++i) values[i + 1] = zones[i];
  CHECK(gi::decode_trigger_effect(9, values) ==
        effect_of({0x26, 0xFF, 0x03, 0x88, 0xC6, 0xFA, 0x3F, 0x00, 0x00, 0x1E, 0x00}));
  values = {};
  CHECK(gi::decode_trigger_effect(9, values) == gi::kEffectOff);
  CHECK(gi::decode_trigger_effect(2, values) == gi::kEffectOff);
  CHECK(gi::decode_trigger_effect(1, values) == gi::TriggerEffect{});
}

TEST(gameinput_trigger_vibration) {
  CHECK(gi::vibration(0) == gi::TriggerEffect{});
  CHECK(gi::vibration(1) == gi::TriggerEffect{});
  CHECK(gi::vibration(65535) == effect_of({0x26, 0xFF, 0x03, 0xFF, 0xFF, 0xFF, 0x3F, 0x00, 0x00, 0x50, 0x00}));
  CHECK(gi::vibration(32768) == effect_of({0x26, 0xFF, 0x03, 0x24, 0x49, 0x92, 0x24, 0x00, 0x00, 0x36, 0x00}));
}

TEST(gameinput_trigger_resolve) {
  gi::TriggerEffects sent;
  sent.left = gi::kEffectOff;
  sent.right = gi::vibration(65535);
  const gi::TriggerEffects next = gi::resolve(sent, gi::TriggerEffects{});
  CHECK(next.left == gi::TriggerEffect{});
  CHECK(next.right == gi::kEffectOff);
  CHECK(!next.lightbar.has_value());
  gi::TriggerEffects wanted;
  wanted.left = gi::vibration(32768);
  CHECK(gi::resolve(sent, wanted).left == gi::vibration(32768));
  CHECK(gi::resolve(sent, wanted).right == gi::kEffectOff);
  CHECK(gi::resolve(gi::TriggerEffects{}, gi::TriggerEffects{}).left == gi::TriggerEffect{});
}

TEST(gameinput_trigger_report_usb) {
  std::array<u8, 16> values{};
  values[0] = 2;
  values[1] = 5;
  gi::TriggerEffects effects;
  effects.left = gi::decode_trigger_effect(3, values);
  effects.right = gi::vibration(32768);
  effects.lightbar = std::array<u8, 3>{0x10, 0x20, 0x30};
  const std::vector<u8> bytes = gi::report_bytes(48, false, 0x1234, 0x5678, effects, effects.lightbar);
  const std::vector<u8> golden{
      0x02, 0x0F, 0x04, 0x56, 0x12, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x26, 0xFF, 0x03, 0x24, 0x49,
      0x92, 0x24, 0x00, 0x00, 0x36, 0x00, 0x21, 0xFC, 0x03, 0x00, 0x49, 0x92, 0x24, 0x00, 0x00, 0x00,
      0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x02, 0x00, 0x00, 0x10, 0x20, 0x30,
  };
  CHECK(bytes.size() == 48);
  CHECK(bytes == golden);
  const std::vector<u8> rest = gi::report_bytes(48, false, 0, 0, gi::TriggerEffects{}, std::nullopt);
  const std::vector<u8> rest_golden{
      0x02, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
      0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
      0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  };
  CHECK(rest.size() == 48);
  CHECK(rest == rest_golden);
}

TEST(gameinput_trigger_report_bluetooth) {
  gi::TriggerEffects effects;
  effects.left = gi::encode_multi_position(0x21, std::array<u8, 10>{1, 2, 3, 4, 5, 6, 7, 8, 0, 0}, 0);
  effects.right = gi::kEffectOff;
  effects.lightbar = std::array<u8, 3>{0x01, 0x02, 0x03};
  const std::vector<u8> bytes = gi::report_bytes(78, true, 0x0ABC, 0x0DEF, effects, effects.lightbar);
  const std::vector<u8> golden{
      0x31, 0x00, 0x10, 0x0F, 0x04, 0x0D, 0x0A, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x05, 0x00, 0x00,
      0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x21, 0xFF, 0x00, 0x88, 0xC6, 0xFA, 0x00, 0x00,
      0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x02, 0x00, 0x00, 0x01,
      0x02, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
      0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xBB, 0x77, 0x92, 0x52,
  };
  CHECK(bytes.size() == 78);
  CHECK(bytes == golden);
  CHECK(bytes[74] == 0xBB);
  CHECK(bytes[75] == 0x77);
  CHECK(bytes[76] == 0x92);
  CHECK(bytes[77] == 0x52);
}

TEST(gameinput_trigger_notch_decide) {
  float recorded = -1.0f;
  CHECK(!gi::notch_decide(9, false, false, 0.5f, recorded));
  CHECK(recorded == -1.0f);
  CHECK(!gi::notch_decide(4, false, true, 0.5f, recorded));
  CHECK(!gi::notch_decide(4, true, false, std::numeric_limits<float>::quiet_NaN(), recorded));
  CHECK(recorded == -1.0f);
  CHECK(gi::notch_decide(9, true, false, 0.0f, recorded));
  CHECK(gi::notch_decide(10, true, false, 0.0f, recorded));
  CHECK(gi::notch_decide(11, true, false, 0.0f, recorded));
  CHECK(!gi::notch_decide(8, true, false, 0.0f, recorded));
  CHECK(recorded == -1.0f);
  CHECK(gi::notch_decide(4, true, true, 0.75f, recorded));
  CHECK(recorded == 0.75f);
  CHECK(gi::notch_decide(4, true, false, 0.80f, recorded));
  CHECK(recorded == 0.75f);
  CHECK(gi::notch_decide(4, true, false, 0.66f, recorded));
  CHECK(recorded == 0.75f);
  CHECK(!gi::notch_decide(4, true, false, 0.86f, recorded));
  CHECK(recorded == -1.0f);
  CHECK(!gi::notch_decide(4, true, false, 0.0f, recorded));
  CHECK(recorded == -1.0f);
}
