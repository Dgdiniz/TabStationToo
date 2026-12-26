// SPDX-FileCopyrightText: 2002-2026 PCSX2 Dev Team
// SPDX-License-Identifier: GPL-3.0+

// Generated code that rounds as SoftRound.h does, and gives the same bits: the vector units' four lanes at a time,
// the EE's unit one number at a time. `mode` is known when the code is generated. The locals a caller lends are
// v128 where nothing else is said, and none of them is an operand or a result.

#pragma once

#include "common/FPControl.h"
#include "wasm/WasmEmitter.h"

namespace RoundEmit
{
	using WasmJit::Function;
	using WasmJit::Simd;
	using WasmJit::s32;
	using WasmJit::s64;
	using WasmJit::u32;
	using WasmJit::u64;
	using WasmJit::u8;

	inline constexpr u32 SIGN = 0x80000000u;
	inline constexpr u64 FLOAT_BITS = 0xffffffffe0000000ull; // of a double: what a float has room for
	// The same doubles' halves, and the floats two of them become.
	inline constexpr u8 HIGH_HALF[16] = {8, 9, 10, 11, 12, 13, 14, 15, 24, 25, 26, 27, 28, 29, 30, 31};
	inline constexpr u8 LOW_HALVES[16] = {0, 1, 2, 3, 4, 5, 6, 7, 16, 17, 18, 19, 20, 21, 22, 23};
	inline constexpr u8 HALF_OF_EACH[16] = {0, 1, 2, 3, 8, 9, 10, 11, 16, 17, 18, 19, 24, 25, 26, 27};

	inline void Splat(Function& f, u32 v) { f.v128_pooled_i32x4(v, v, v, v); }

	/// Of the two vectors on the stack, the first one's lanes in dest (bit 3 is lane 0) and the second one's others.
	/// A shuffle, which engines know for a blend: one instruction where a select takes three and a constant.
	inline void Merge(Function& f, u32 dest)
	{
		u8 lanes[16];
		for (u32 i = 0; i < 16; i++)
			lanes[i] = static_cast<u8>((dest & (8 >> (i / 4))) ? i : i + 16);
		f.shuffle(lanes);
	}

	/// Adds to the bits on the stack those of the mask on it: -1 where the float is to move. The next float down
	/// from a positive one, and up from a negative one, has the bits before its own (SoftRound::Settle).
	inline void Move(Function& f, FPRoundMode mode, u32 nearest)
	{
		if (mode != FPRoundMode::ChopZero) // to the next float up or down, whatever its sign: 1 or -1
		{
			f.local_get(nearest);
			f.i32_const(31);
			f.simd(Simd::I32x4ShrS);
			Splat(f, 1);
			f.simd(Simd::V128Or);
			f.simd(Simd::V128And);
		}
		f.simd(mode == FPRoundMode::NegativeInfinity ? Simd::I32x4Sub : Simd::I32x4Add);
	}

	/// The lanes of an instruction's dest field, whose bit 3 is lane 0: which halves of a vector hold any of them.
	inline constexpr u32 ALL_LANES = 0xf, LOW_LANES = 0xc, HIGH_LANES = 0x3;

	/// out = the doubles in lo (lanes 0 and 1) and hi (lanes 2 and 3) as floats (SoftRound::FromDouble): the lanes in
	/// `lanes`, and anything in the others. When cut, a half with none of them is not read.
	inline void FromDoubles(Function& f, FPRoundMode mode, u32 lo, u32 hi, u32 lanes, u32 out)
	{
		const auto demote = [&](u32 half) {
			f.local_get(half);
			if (mode == FPRoundMode::ChopZero)
			{
				f.v128_pooled_i32x4(static_cast<u32>(FLOAT_BITS), static_cast<u32>(FLOAT_BITS >> 32),
					static_cast<u32>(FLOAT_BITS), static_cast<u32>(FLOAT_BITS >> 32));
				f.simd(Simd::V128And);
			}
			f.simd(Simd::F32x4DemoteF64x2Zero);
		};
		if (mode == FPRoundMode::ChopZero && !(lanes & HIGH_LANES))
		{
			demote(lo);
			f.local_set(out);
			return;
		}
		if (mode == FPRoundMode::ChopZero && !(lanes & LOW_LANES))
		{
			demote(hi);
			f.shuffle1(LOW_HALVES, out);
			f.local_set(out);
			return;
		}
		demote(lo);
		demote(hi);
		f.shuffle(LOW_HALVES);
		if (mode == FPRoundMode::ChopZero || mode == FPRoundMode::Nearest)
		{
			f.local_set(out);
			return;
		}
		f.local_tee(out);
		const Simd beyond = (mode == FPRoundMode::PositiveInfinity) ? Simd::F64x2Lt : Simd::F64x2Gt;
		f.local_get(out);
		f.simd(Simd::F64x2PromoteLowF32x4);
		f.local_get(lo);
		f.simd(beyond);
		f.local_get(out);
		f.local_get(out);
		f.shuffle(HIGH_HALF);
		f.simd(Simd::F64x2PromoteLowF32x4);
		f.local_get(hi);
		f.simd(beyond);
		f.shuffle(HALF_OF_EACH);
		Move(f, mode, out);
		f.local_set(out);
	}

	/// A factor of a product: the local with its floats. same: the four are one number.
	struct Factor
	{
		u32 v = 0;
		bool same = false;
	};

	/// out = a * b in the lanes of `lanes`, exact in double precision before it is rounded; the others get anything.
	inline void Mul(Function& f, FPRoundMode mode, const Factor& a, const Factor& b, u32 lanes, u32 out, u32 lo, u32 hi)
	{
		if (mode == FPRoundMode::Nearest)
		{
			f.local_get(a.v);
			f.local_get(b.v);
			f.simd(Simd::F32x4Mul);
			f.local_set(out);
			return;
		}
		if (mode != FPRoundMode::ChopZero)
			lanes = ALL_LANES;
		const auto half = [&](const Factor& x, u32 which) {
			f.local_get(x.v);
			if (which && !x.same)
			{
				f.local_get(x.v);
				f.shuffle(HIGH_HALF);
			}
			f.simd(Simd::F64x2PromoteLowF32x4);
		};
		const bool low = (lanes & LOW_LANES) != 0, high = (lanes & HIGH_LANES) != 0;
		const bool once = low && high && b.same; // one number: its double serves both halves
		if (low)
		{
			half(a, 0);
			half(b, 0);
			if (once)
				f.local_tee(hi);
			f.simd(Simd::F64x2Mul);
			f.local_set(lo);
		}
		if (high)
		{
			half(a, 1);
			if (once)
				f.local_get(hi);
			else
				half(b, 1);
			f.simd(Simd::F64x2Mul);
			f.local_set(hi);
		}
		FromDoubles(f, mode, lo, hi, lanes, out);
	}

	/// out = a + b, or a - b: the nearest sum, moved by what it left out of the two (SoftRound::Add).
	inline void Add(Function& f, FPRoundMode mode, u32 a, u32 b, bool subtract, u32 out, u32 b_in_sum, u32 rest)
	{
		f.local_get(a);
		f.local_get(b);
		f.simd(subtract ? Simd::F32x4Sub : Simd::F32x4Add);
		f.local_set(out);
		if (mode == FPRoundMode::Nearest)
			return;
		f.local_get(a);
		f.local_get(out);
		f.local_get(out);
		f.local_get(a);
		f.simd(Simd::F32x4Sub);
		f.local_tee(b_in_sum);
		f.simd(Simd::F32x4Sub);
		f.simd(Simd::F32x4Sub);
		f.local_get(b);
		f.local_get(b_in_sum);
		f.simd(subtract ? Simd::F32x4Add : Simd::F32x4Sub);
		f.simd(subtract ? Simd::F32x4Sub : Simd::F32x4Add);
		f.local_set(rest);
		f.local_get(out);
		f.local_get(rest);
		if (mode == FPRoundMode::ChopZero)
		{
			f.local_get(out);
			Splat(f, SIGN);
			f.simd(Simd::V128And);
			f.simd(Simd::V128Xor);
		}
		Splat(f, 0);
		f.simd(mode == FPRoundMode::PositiveInfinity ? Simd::F32x4Gt : Simd::F32x4Lt);
		Move(f, mode, out);
		if (mode == FPRoundMode::NegativeInfinity) // SoftRound::SumOfZero
		{
			f.local_get(a);
			f.local_get(b);
			if (subtract)
			{
				Splat(f, SIGN);
				f.simd(Simd::V128Xor);
			}
			f.simd(Simd::V128Or);
			Splat(f, SIGN);
			f.simd(Simd::V128And);
			f.local_get(out);
			Splat(f, 0);
			f.simd(Simd::F32x4Eq); // the exact sum is 0 only where the nearest one is
			f.simd(Simd::V128And);
			f.simd(Simd::V128Or);
		}
		f.local_set(out);
	}

	/// out = the integers in x as floats.
	inline void FromInts(Function& f, FPRoundMode mode, u32 x, u32 out, u32 lo, u32 hi)
	{
		f.local_get(x);
		if (mode == FPRoundMode::Nearest)
		{
			f.simd(Simd::F32x4ConvertI32x4S);
			f.local_set(out);
			return;
		}
		f.simd(Simd::F64x2ConvertLowI32x4S);
		f.local_set(lo);
		f.local_get(x);
		f.local_get(x);
		f.shuffle(HIGH_HALF);
		f.simd(Simd::F64x2ConvertLowI32x4S);
		f.local_set(hi);
		FromDoubles(f, mode, lo, hi, ALL_LANES, out);
	}

	/// The f64 on the stack as an f32 (SoftRound::FromDouble). value is an f64 local and bits an i32 one.
	inline void FromDouble(Function& f, FPRoundMode mode, u32 value, u32 bits)
	{
		if (mode == FPRoundMode::ChopZero)
		{
			f.i64_reinterpret_f64();
			f.i64_const(static_cast<s64>(FLOAT_BITS));
			f.i64_and();
			f.f64_reinterpret_i64();
			f.f32_demote_f64();
			return;
		}
		if (mode == FPRoundMode::Nearest)
		{
			f.f32_demote_f64();
			return;
		}
		f.local_tee(value);
		f.f32_demote_f64();
		f.i32_reinterpret_f32();
		f.local_tee(bits);
		f.local_get(bits);
		f.i32_const(31);
		f.i32_shr_s();
		f.i32_const(1);
		f.i32_or();
		f.i32_const(0);
		f.local_get(bits);
		f.f32_reinterpret_i32();
		f.f64_promote_f32();
		f.local_get(value);
		if (mode == FPRoundMode::PositiveInfinity)
			f.f64_lt();
		else
			f.f64_gt();
		f.select();
		if (mode == FPRoundMode::PositiveInfinity)
			f.i32_add();
		else
			f.i32_sub();
		f.f32_reinterpret_i32();
	}
} // namespace RoundEmit
