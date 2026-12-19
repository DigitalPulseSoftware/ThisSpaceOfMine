// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#pragma once

#ifndef TSOM_COMMONLIB_UTILITY_CHUNKCOMPRESSOR_HPP
#define TSOM_COMMONLIB_UTILITY_CHUNKCOMPRESSOR_HPP

#include <CommonLib/Export.hpp>
#include <span>
#include <vector>

namespace tsom
{
	class TSOM_COMMONLIB_API ChunkCompressor
	{
		public:
			static constexpr Nz::UInt32 NotCompressed = 0;

			ChunkCompressor() = delete;
			ChunkCompressor(const ChunkCompressor&) = delete;
			ChunkCompressor(ChunkCompressor&&) = delete;
			~ChunkCompressor() = delete;

			ChunkCompressor& operator=(const ChunkCompressor&) = delete;
			ChunkCompressor& operator=(ChunkCompressor&&) = delete;

			static Nz::UInt32 Compress(std::span<const Nz::UInt8> chunkData, std::vector<Nz::UInt8>& compressorData);
			static void Decompress(Nz::UInt32 version, std::span<const Nz::UInt8> compressedData, std::vector<Nz::UInt8>& chunkData);
	};
}

#include <CommonLib/Utility/ChunkCompressor.inl>

#endif // TSOM_COMMONLIB_UTILITY_CHUNKCOMPRESSOR_HPP
