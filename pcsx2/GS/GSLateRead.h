// SPDX-FileCopyrightText: 2002-2026 PCSX2 Dev Team
// SPDX-License-Identifier: GPL-3.0+

#pragma once

#include "common/Pcsx2Types.h"

#include <atomic>

/// A read of what the card drew whose bytes the EE takes later (MTGS::InitAndReadFIFO() with LateReadbacks). The EE
/// asks for it; the GS thread records the copy out of the target and goes on; the card brings the bytes straight into
/// bytes[], while that thread waits for work or lets its event loop run. A read the renderer cannot make so is made as
/// any other, the GS thread waiting for it, and its bytes are taken later all the same.
struct GSLateRead
{
	static constexpr u32 MAX_SIZE = 64; ///< dots a side
	static constexpr u32 ROW_BYTES = 256; ///< a row as the card copies it (WebGPU aligns rows to 256 bytes)

	enum State : u32
	{
		Free, ///< holds nothing
		Asked, ///< by the EE; the GS thread has not come to it
		Recorded, ///< the copy is on its way through the card
		Copied, ///< bytes[] holds the card's copy: rows of ROW_BYTES, four bytes a dot
		Read, ///< bytes[] holds what the game reads
	};

	std::atomic<u32> state{Free};
	u32 number = 0; ///< in the order the EE asked for them
	u32 qwc = 0;
	// The size of a Copied one, and how many of a dot's bytes the game reads.
	u32 width = 0;
	u32 height = 0;
	u32 dot_bytes = 0;
	alignas(16) u8 bytes[MAX_SIZE * ROW_BYTES];
};
