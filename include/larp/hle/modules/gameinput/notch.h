#pragma once

#include <cmath>

#include "larp/core/base.h"

namespace larp::hle::gameinput {

inline constexpr float kNotchTolerance = 0.1f;

[[nodiscard]] constexpr bool notch_decide(u8 klass, bool gated, bool geared, float throttle,
                                          float& recorded) noexcept {
  if (!gated || !std::isfinite(throttle)) return false;
  if (klass >= 9 && klass <= 11) return true;
  if (geared) {
    recorded = throttle;
    return true;
  }
  if (recorded + kNotchTolerance > throttle && throttle > recorded - kNotchTolerance) return true;
  recorded = -1.0f;
  return false;
}

}  // namespace larp::hle::gameinput
