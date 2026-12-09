#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <span>
#include <vector>

#include "larp/core/base.h"
#include "larp/core/crc32.h"

namespace larp::hle::gameinput {

using TriggerEffect = std::array<u8, 11>;

struct TriggerEffects {
  TriggerEffect left{};
  TriggerEffect right{};
  std::optional<std::array<u8, 3>> lightbar;

  friend constexpr bool operator==(const TriggerEffects&, const TriggerEffects&) = default;
};

inline constexpr TriggerEffect kEffectOff{0x05};

[[nodiscard]] constexpr TriggerEffect encode_multi_position(u8 mode, const std::array<u8, 10>& strengths,
                                                            u8 frequency) {
  TriggerEffect effect{};
  u32 mask = 0;
  u32 packed = 0;
  for (usize zone = 0; zone < 10; ++zone) {
    const u8 strength = strengths[zone];
    if (strength == 0) continue;
    mask |= 1u << zone;
    const u32 force = static_cast<u32>((strength < 8 ? strength : 8) - 1);
    packed |= force << (3 * zone);
  }
  if (mask == 0) return kEffectOff;
  effect[0] = mode;
  effect[1] = static_cast<u8>(mask & 0xFF);
  effect[2] = static_cast<u8>((mask >> 8) & 0x03);
  effect[3] = static_cast<u8>(packed & 0xFF);
  effect[4] = static_cast<u8>((packed >> 8) & 0xFF);
  effect[5] = static_cast<u8>((packed >> 16) & 0xFF);
  effect[6] = static_cast<u8>((packed >> 24) & 0xFF);
  effect[9] = frequency;
  return effect;
}

[[nodiscard]] inline TriggerEffect decode_trigger_effect(i32 kind, const std::array<u8, 16>& values) {
  std::array<u8, 10> strengths{};
  switch (kind) {
    case 2:
      return kEffectOff;
    case 3: {
      const usize position = std::min<usize>(values[0], 9);
      const u8 strength = std::min<u8>(values[1], 8);
      for (usize zone = position; zone < strengths.size(); ++zone) strengths[zone] = strength;
      return encode_multi_position(0x21, strengths, 0);
    }
    case 4: {
      const u8 start = std::clamp<u8>(values[0], 2, 7);
      const u8 end = std::clamp<u8>(values[1], static_cast<u8>(start + 1), 8);
      const u8 strength = std::min<u8>(values[2], 8);
      if (strength == 0) return kEffectOff;
      TriggerEffect effect{};
      const u16 mask = static_cast<u16>((1u << start) | (1u << end));
      effect[0] = 0x25;
      effect[1] = static_cast<u8>(mask & 0xFF);
      effect[2] = static_cast<u8>((mask >> 8) & 0x03);
      effect[3] = static_cast<u8>((strength - 1) & 7);
      return effect;
    }
    case 5: {
      const u8 frequency = values[2];
      if (frequency == 0) return kEffectOff;
      const usize position = std::min<usize>(values[0], 9);
      const u8 amplitude = std::min<u8>(values[1], 8);
      for (usize zone = position; zone < strengths.size(); ++zone) strengths[zone] = amplitude;
      TriggerEffect effect = encode_multi_position(0x26, strengths, frequency);
      if (effect[0] == 0x26) effect[9] = frequency;
      return effect;
    }
    case 7:
      std::copy_n(values.begin(), strengths.size(), strengths.begin());
      return encode_multi_position(0x21, strengths, 0);
    case 8: {
      const u8 start = std::min<u8>(values[0], 8);
      const u8 end = std::clamp<u8>(values[1], static_cast<u8>(start + 1), 9);
      const float slope = (static_cast<float>(values[3]) - static_cast<float>(values[2])) /
                          static_cast<float>(end - start);
      for (usize zone = start; zone <= end; ++zone) {
        strengths[zone] = static_cast<u8>(std::lround(static_cast<float>(values[2]) +
                                                      slope * static_cast<float>(zone - start)));
      }
      for (usize zone = static_cast<usize>(end) + 1; zone < strengths.size(); ++zone) strengths[zone] = values[3];
      return encode_multi_position(0x21, strengths, 0);
    }
    case 9: {
      if (values[0] == 0) return kEffectOff;
      std::copy_n(values.begin() + 1, strengths.size(), strengths.begin());
      return encode_multi_position(0x26, strengths, values[0]);
    }
    default:
      return TriggerEffect{};
  }
}

[[nodiscard]] inline TriggerEffect vibration(u16 level) {
  if (level == 0) return TriggerEffect{};
  const float clamped = static_cast<float>(level) / 65535.0f;
  const u8 force = static_cast<u8>(std::lround(clamped * 7.0f));
  if (force == 0) return TriggerEffect{};
  std::array<u8, 10> strengths{};
  strengths.fill(static_cast<u8>(force + 1));
  return encode_multi_position(0x26, strengths, static_cast<u8>(std::lround(28.0f + clamped * 52.0f)));
}

[[nodiscard]] inline TriggerEffects resolve(const TriggerEffects& sent, const TriggerEffects& wanted) {
  const auto one = [](const TriggerEffect& prev, const TriggerEffect& next) -> TriggerEffect {
    if (next[0] != 0) return next;
    if (prev[0] != 0 && prev[0] != 0x05) return kEffectOff;
    return TriggerEffect{};
  };
  TriggerEffects out;
  out.left = one(sent.left, wanted.left);
  out.right = one(sent.right, wanted.right);
  return out;
}

[[nodiscard]] inline std::vector<u8> report_bytes(usize length, bool bluetooth, u16 low, u16 high,
                                                  const TriggerEffects& effects,
                                                  const std::optional<std::array<u8, 3>>& lightbar) {
  const usize common = bluetooth ? 3 : 1;
  std::vector<u8> bytes(std::max<usize>(length, bluetooth ? 78 : 48), 0);
  if (bluetooth) {
    bytes[0] = 0x31;
    bytes[1] = 0x00;
    bytes[2] = 0x10;
  } else {
    bytes[0] = 0x02;
  }
  bytes[common] = 0x03;
  if (effects.right[0] != 0) {
    bytes[common] |= 0x04;
    for (usize i = 0; i < 11; ++i) bytes[common + 10 + i] = effects.right[i];
  }
  if (effects.left[0] != 0) {
    bytes[common] |= 0x08;
    for (usize i = 0; i < 11; ++i) bytes[common + 21 + i] = effects.left[i];
  }
  bytes[common + 2] = static_cast<u8>(high >> 8);
  bytes[common + 3] = static_cast<u8>(low >> 8);
  if (lightbar) {
    bytes[common + 1] |= 0x04;
    bytes[common + 38] |= 0x02;
    bytes[common + 41] = 0x02;
    bytes[common + 44] = (*lightbar)[0];
    bytes[common + 45] = (*lightbar)[1];
    bytes[common + 46] = (*lightbar)[2];
  }
  if (bluetooth) {
    const u8 header = 0xA2;
    const u32 crc = crc32(crc32(0, std::span<const u8>(&header, 1)), std::span<const u8>(bytes.data(), 74));
    bytes[74] = static_cast<u8>(crc & 0xFF);
    bytes[75] = static_cast<u8>((crc >> 8) & 0xFF);
    bytes[76] = static_cast<u8>((crc >> 16) & 0xFF);
    bytes[77] = static_cast<u8>((crc >> 24) & 0xFF);
  }
  return bytes;
}

}  // namespace larp::hle::gameinput
