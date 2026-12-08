// Copyright 2024, Toyota Motor Corporation
//
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

#include "arene/base/math/gcd.hpp"

#include <gtest/gtest.h>

#include "arene/base/stdlib_choice/cstdint.hpp"
#include "arene/base/stdlib_choice/numeric_limits.hpp"
#include "arene/base/testing/gtest.hpp"

namespace {
/// @test `gcd` returns the expected value, simple case.
TEST(GCD, Simple) { STATIC_ASSERT_EQ(arene::base::gcd(1, 2), 1); }

/// @test `gcd` returns the expected value.
TEST(GCD, CalculatedValueCorrect) {
  STATIC_ASSERT_EQ(arene::base::gcd(42, 56), 14);
  STATIC_ASSERT_EQ(arene::base::gcd(461952, 116298), 18);
  STATIC_ASSERT_EQ(arene::base::gcd(7966496, 314080416), 32);
  STATIC_ASSERT_EQ(arene::base::gcd(24826148, 45296490), 526);
}

/// @test `gcd` returns the expected value, using 0 as numerator and denominator.
TEST(GCD, ZeroArgument) {
  STATIC_ASSERT_EQ(arene::base::gcd(12, 0), 12);
  STATIC_ASSERT_EQ(arene::base::gcd(0, 12), 12);
  STATIC_ASSERT_EQ(arene::base::gcd(0, 0), 0);
}

/// @test `gcd` returns the expected value, using prime numbers.
TEST(GCD, PrimeNumbers) {
  STATIC_ASSERT_EQ(arene::base::gcd(1001639, 5001707), 1);
  STATIC_ASSERT_EQ(arene::base::gcd(1001639, 1001639), 1001639);
}

/// @test `gcd` returns positive values even when operands are negative.
TEST(GCD, NegativeOperands) {
  STATIC_ASSERT_EQ(arene::base::gcd(-42, 56), 14);
  STATIC_ASSERT_EQ(arene::base::gcd(461952, -116298), 18);
  STATIC_ASSERT_EQ(arene::base::gcd(-7966496, -314080416), 32);

  STATIC_ASSERT_EQ(arene::base::gcd(-7, 0), 7);
  STATIC_ASSERT_EQ(arene::base::gcd(0, -7), 7);
  STATIC_ASSERT_EQ(arene::base::gcd(3, -2), 1);
  STATIC_ASSERT_EQ(arene::base::gcd(-3, 2), 1);
  STATIC_ASSERT_EQ(arene::base::gcd(-3, -2), 1);
}

/// @test `gcd` with the minimum value of a signed type and -1 returns 1 instead of overflowing in `min % -1`
TEST(GCD, MinimumValueAndMinusOne) {
  constexpr auto int_min = std::numeric_limits<std::int32_t>::min();
  STATIC_ASSERT_EQ(arene::base::gcd(int_min, std::int32_t{-1}), std::int32_t{1});
  STATIC_ASSERT_EQ(arene::base::gcd(std::int32_t{-1}, int_min), std::int32_t{1});

  constexpr auto int64_min = std::numeric_limits<std::int64_t>::min();
  STATIC_ASSERT_EQ(arene::base::gcd(int64_min, std::int64_t{-1}), std::int64_t{1});
  STATIC_ASSERT_EQ(arene::base::gcd(std::int64_t{-1}, int64_min), std::int64_t{1});
}

/// @test `gcd` with the minimum value of a signed type and -1 does not trap at runtime
TEST(GCD, MinimumValueAndMinusOneAtRuntime) {
  std::int32_t volatile lhs{std::numeric_limits<std::int32_t>::min()};
  std::int32_t volatile rhs{-1};
  EXPECT_EQ(arene::base::gcd<std::int32_t>(lhs, rhs), std::int32_t{1});
}

/// @test `gcd` works with integral types narrower than `int`
TEST(GCD, NarrowIntegralTypes) {
  STATIC_ASSERT_EQ(arene::base::gcd(std::int8_t{12}, std::int8_t{18}), std::int8_t{6});
  STATIC_ASSERT_EQ(arene::base::gcd(std::int8_t{-128}, std::int8_t{-1}), std::int8_t{1});
  STATIC_ASSERT_EQ(arene::base::gcd(std::uint8_t{12}, std::uint8_t{18}), std::uint8_t{6});
  STATIC_ASSERT_EQ(arene::base::gcd(std::int16_t{-42}, std::int16_t{56}), std::int16_t{14});
  STATIC_ASSERT_EQ(arene::base::gcd(std::uint16_t{461}, std::uint16_t{0}), std::uint16_t{461});
}

/// @test `gcd` with unsigned operands equal to the maximum value is unaffected by the signed -1 handling
TEST(GCD, UnsignedMaximumValue) {
  constexpr auto uint_max = std::numeric_limits<std::uint32_t>::max();
  STATIC_ASSERT_EQ(arene::base::gcd(std::uint32_t{5}, uint_max), std::uint32_t{5});
  STATIC_ASSERT_EQ(arene::base::gcd(uint_max, uint_max), uint_max);
  STATIC_ASSERT_EQ(arene::base::gcd(std::uint32_t{6}, uint_max), std::uint32_t{3});
}
}  // namespace
