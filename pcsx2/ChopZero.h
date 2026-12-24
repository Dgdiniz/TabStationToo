// SPDX-FileCopyrightText: 2002-2026 PCSX2 Dev Team
// SPDX-License-Identifier: GPL-3.0+

#pragma once

#include "common/Pcsx2Defs.h"

#include <bit>
#include <cmath>

// The PS2's floating point units drop the bits of a result that do not fit in it. PCSX2 has the processor
// it runs on do the same (FPControlRegister, FPRoundMode::ChopZero), and WebAssembly has no such mode: every
// operation gives the nearest number, whose last bit may be one more. These work a result out in double
// precision and take the bits that fit.
namespace ChopZero
{
	/// value as a float, its last bit never rounded up. rest is what value itself left out of the exact
	/// result, 0 when it left nothing.
	static __fi float FromDouble(double value, double rest = 0.0)
	{
		const float nearest = static_cast<float>(value);
		const double back = nearest;
		const bool up = std::fabs(back) > std::fabs(value) || (back == value && rest != 0.0 && (rest < 0.0) != (value < 0.0));
		return up ? std::bit_cast<float>(std::bit_cast<u32>(nearest) - 1) : nearest;
	}

	static __fi float Add(float a, float b)
	{
		const double x = a, y = b, sum = x + y;
		const double y_in_sum = sum - x;
		return FromDouble(sum, (x - (sum - y_in_sum)) + (y - y_in_sum));
	}

	static __fi float Sub(float a, float b) { return Add(a, -b); }

	// Exact in double precision: 24 bits by 24 bits.
	static __fi float Mul(float a, float b) { return FromDouble(static_cast<double>(a) * static_cast<double>(b)); }

	// Of two floats, neither is so close to a float in double precision without being it.
	static __fi float Div(float a, float b) { return FromDouble(static_cast<double>(a) / static_cast<double>(b)); }
	static __fi float Sqrt(float a) { return FromDouble(std::sqrt(static_cast<double>(a))); }

	static __fi float FromInt(s32 value) { return FromDouble(static_cast<double>(value)); }
} // namespace ChopZero
