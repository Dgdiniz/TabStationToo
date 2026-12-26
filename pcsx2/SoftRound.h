// SPDX-FileCopyrightText: 2002-2026 PCSX2 Dev Team
// SPDX-License-Identifier: GPL-3.0+

#pragma once

#include "common/FPControl.h"
#include "common/Pcsx2Defs.h"

#include <algorithm>
#include <bit>
#include <cmath>

// The PS2's floating point units drop the bits of a result that do not fit in it, and GameIndex.yaml has some
// games round another way. PCSX2 has the processor it runs on do it (FPControlRegister). WebAssembly has no such
// setting: every operation gives the nearest number, one more in its last bit about half the time, and a game that
// adds results up for long goes somewhere else. These give what a processor set to `mode` gives.
//
// The operands are finite. A result too large for a float comes as infinity in every mode, and one too small for a
// normal float as any that small: the callers put the PS2's largest number and 0 in their place. At those two ends
// a result may be the float beside the right one: the difference between the largest float and another, and a cut
// product or quotient just below the smallest normal float.
namespace SoftRound
{
	/// How the arithmetic that runs on this thread is to be rounded, where the processor does not do it by itself.
	static __fi FPRoundMode Current()
	{
#ifdef ARCH_WASM
		return FPControlRegister::GetCurrent().GetRoundMode();
#else
		return FPRoundMode::Nearest;
#endif
	}

	/// nearest, or the float beside it that mode asks for. rest has the sign of what nearest lacks of the exact
	/// result, and is 0 when it lacks nothing; it is not a number when nearest is infinity.
	static __fi float Settle(FPRoundMode mode, float nearest, float rest)
	{
		const u32 bits = std::bit_cast<u32>(nearest);
		const u32 up = 1u | static_cast<u32>(static_cast<s32>(bits) >> 31); // bits + up is the next float up
		switch (mode)
		{
			case FPRoundMode::ChopZero:
				return (std::bit_cast<float>(std::bit_cast<u32>(rest) ^ (bits & 0x80000000u)) < 0.0f) ? std::bit_cast<float>(bits - 1) : nearest;
			case FPRoundMode::PositiveInfinity:
				return (rest > 0.0f) ? std::bit_cast<float>(bits + up) : nearest;
			case FPRoundMode::NegativeInfinity:
				return (rest < 0.0f) ? std::bit_cast<float>(bits - up) : nearest;
			default:
				return nearest;
		}
	}

	/// value as a float. value is exact, or no float lies between it and the exact result.
	static __fi float FromDouble(FPRoundMode mode, double value)
	{
		if (mode == FPRoundMode::ChopZero)
			return static_cast<float>(std::bit_cast<double>(std::bit_cast<u64>(value) & 0xffffffffe0000000ull));
		const float nearest = static_cast<float>(value);
		if (mode == FPRoundMode::Nearest)
			return nearest;
		const double back = nearest;
		return Settle(mode, nearest, (back < value) ? 1.0f : (back > value) ? -1.0f : 0.0f);
	}

	/// result, a sum of a and b, with the sign a processor rounding down gives a sum of 0: minus, unless both are +0.
	static __fi float SumOfZero(FPRoundMode mode, float result, float a, float b)
	{
		if (mode != FPRoundMode::NegativeInfinity || result != 0.0f)
			return result;
		return std::bit_cast<float>(std::bit_cast<u32>(result) | ((std::bit_cast<u32>(a) | std::bit_cast<u32>(b)) & 0x80000000u));
	}

	static __fi float Add(FPRoundMode mode, float a, float b)
	{
		const float sum = a + b;
		if (mode == FPRoundMode::Nearest)
			return sum;
		// What the sum left out of the two, exactly (Knuth's two-sum).
		const float b_in_sum = sum - a;
		const float rest = (a - (sum - b_in_sum)) + (b - b_in_sum);
		return SumOfZero(mode, Settle(mode, sum, rest), a, b);
	}

	static __fi float Sub(FPRoundMode mode, float a, float b) { return Add(mode, a, -b); }

	/// a + b by the EE's adder, which keeps one bit below the last one of the larger operand: what the smaller has
	/// below that is dropped first (FPU_ADD_SUB, x86/iFPU.cpp).
	static __fi float AddGuarded(FPRoundMode mode, float a, float b)
	{
		const u32 larger = std::max(std::bit_cast<u32>(a) & 0x7fffffffu, std::bit_cast<u32>(b) & 0x7fffffffu);
		const u64 exponent = static_cast<u64>(larger & 0x7f800000u) << 29; // where a double has its own
		const double in_units = std::bit_cast<double>((1174ull << 52) - exponent); // units of that bit
		const double unit = std::bit_cast<double>((872ull << 52) + exponent);
		const double sum = (std::trunc(a * in_units) + std::trunc(b * in_units)) * unit;
		return SumOfZero(mode, FromDouble(mode, sum), a, b);
	}

	// Exact in double precision: 24 bits by 24 bits.
	static __fi float Mul(FPRoundMode mode, float a, float b)
	{
		return (mode == FPRoundMode::Nearest) ? a * b : FromDouble(mode, static_cast<double>(a) * static_cast<double>(b));
	}

	// Of two floats, neither is so close to a float in double precision without being it.
	static __fi float Div(FPRoundMode mode, float a, float b)
	{
		return (mode == FPRoundMode::Nearest) ? a / b : FromDouble(mode, static_cast<double>(a) / static_cast<double>(b));
	}
	static __fi float Sqrt(FPRoundMode mode, float a)
	{
		return (mode == FPRoundMode::Nearest) ? std::sqrt(a) : FromDouble(mode, std::sqrt(static_cast<double>(a)));
	}

	static __fi float FromInt(FPRoundMode mode, s32 value)
	{
		return (mode == FPRoundMode::Nearest) ? static_cast<float>(value) : FromDouble(mode, static_cast<double>(value));
	}
} // namespace SoftRound
