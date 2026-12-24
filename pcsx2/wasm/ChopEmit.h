// SPDX-FileCopyrightText: 2002-2026 PCSX2 Dev Team
// SPDX-License-Identifier: GPL-3.0+

// Generated code whose results are cut as the PS2 cuts them, four lanes at a time: what ChopZero.h does for
// one number, and the same bits. The operands are finite, and every local is a v128 the caller lends.

#pragma once

#include "wasm/WasmEmitter.h"

namespace ChopEmit
{
	using WasmJit::Function;
	using WasmJit::Simd;
	using WasmJit::u8;
	using WasmJit::u32;

	inline constexpr u8 HIGH_HALF[16] = {8, 9, 10, 11, 12, 13, 14, 15, 8, 9, 10, 11, 12, 13, 14, 15};

	/// out = the doubles in lo (lanes 0 and 1) and hi (lanes 2 and 3) as floats, their last bit never rounded up.
	inline void FromDoubles(Function& f, u32 lo, u32 hi, u32 out)
	{
		static constexpr u8 LOW_HALVES[16] = {0, 1, 2, 3, 4, 5, 6, 7, 16, 17, 18, 19, 20, 21, 22, 23};
		static constexpr u8 HALF_OF_EACH[16] = {0, 1, 2, 3, 8, 9, 10, 11, 16, 17, 18, 19, 24, 25, 26, 27};
		f.local_get(lo);
		f.simd(Simd::F32x4DemoteF64x2Zero);
		f.local_get(hi);
		f.simd(Simd::F32x4DemoteF64x2Zero);
		f.shuffle(LOW_HALVES);
		f.local_tee(out);
		// -1 in the lanes that came out further from 0 than the double: the float before, by its bits.
		f.local_get(out);
		f.simd(Simd::F64x2PromoteLowF32x4);
		f.simd(Simd::F64x2Abs);
		f.local_get(lo);
		f.simd(Simd::F64x2Abs);
		f.simd(Simd::F64x2Gt);
		f.local_get(out);
		f.local_get(out);
		f.shuffle(HIGH_HALF);
		f.simd(Simd::F64x2PromoteLowF32x4);
		f.simd(Simd::F64x2Abs);
		f.local_get(hi);
		f.simd(Simd::F64x2Abs);
		f.simd(Simd::F64x2Gt);
		f.shuffle(HALF_OF_EACH);
		f.simd(Simd::I32x4Add);
		f.local_set(out);
	}

	/// out = a * b, exact in double precision before it is cut.
	inline void Mul(Function& f, u32 a, u32 b, u32 out, u32 lo, u32 hi)
	{
		f.local_get(a);
		f.simd(Simd::F64x2PromoteLowF32x4);
		f.local_get(b);
		f.simd(Simd::F64x2PromoteLowF32x4);
		f.simd(Simd::F64x2Mul);
		f.local_set(lo);
		f.local_get(a);
		f.local_get(a);
		f.shuffle(HIGH_HALF);
		f.simd(Simd::F64x2PromoteLowF32x4);
		f.local_get(b);
		f.local_get(b);
		f.shuffle(HIGH_HALF);
		f.simd(Simd::F64x2PromoteLowF32x4);
		f.simd(Simd::F64x2Mul);
		f.local_set(hi);
		FromDoubles(f, lo, hi, out);
	}

	/// out = a + b, or a - b. The nearest sum, and what it left out (the two-sum, exact in the operands' own
	/// precision): where the two have opposite signs the sum was rounded up. out is none of the operands.
	inline void Add(Function& f, u32 a, u32 b, bool subtract, u32 out, u32 part, u32 rest)
	{
		// Too large is the largest, not infinity: the sum, and b taken back from a sum that was rounded up.
		const auto finite = [&f] {
			f.v128_pooled_i32x4(0x7f7fffff, 0x7f7fffff, 0x7f7fffff, 0x7f7fffff);
			f.simd(Simd::F32x4PMin);
			f.v128_pooled_i32x4(0xff7fffff, 0xff7fffff, 0xff7fffff, 0xff7fffff);
			f.simd(Simd::F32x4PMax);
		};
		f.local_get(a);
		f.local_get(b);
		f.simd(subtract ? Simd::F32x4Sub : Simd::F32x4Add);
		finite();
		f.local_tee(out);
		f.local_get(a);
		f.simd(Simd::F32x4Sub);
		finite();
		f.local_set(part); // b as the sum has it
		f.local_get(a);
		f.local_get(out);
		f.local_get(part);
		f.simd(Simd::F32x4Sub);
		f.simd(Simd::F32x4Sub);
		f.local_get(b);
		f.local_get(part);
		f.simd(subtract ? Simd::F32x4Add : Simd::F32x4Sub);
		f.simd(subtract ? Simd::F32x4Sub : Simd::F32x4Add);
		f.local_set(rest);
		f.local_get(out);
		f.local_get(rest);
		f.local_get(out);
		f.simd(Simd::V128Xor);
		f.i32_const(31);
		f.simd(Simd::I32x4ShrS);
		f.local_get(rest);
		f.v128_pooled_i32x4(0, 0, 0, 0);
		f.simd(Simd::F32x4Ne);
		f.simd(Simd::V128And);
		f.simd(Simd::I32x4Add);
		f.local_set(out);
	}

	/// out = the integers in x as floats.
	inline void FromInts(Function& f, u32 x, u32 out, u32 lo, u32 hi)
	{
		f.local_get(x);
		f.simd(Simd::F64x2ConvertLowI32x4S);
		f.local_set(lo);
		f.local_get(x);
		f.local_get(x);
		f.shuffle(HIGH_HALF);
		f.simd(Simd::F64x2ConvertLowI32x4S);
		f.local_set(hi);
		FromDoubles(f, lo, hi, out);
	}
} // namespace ChopEmit
