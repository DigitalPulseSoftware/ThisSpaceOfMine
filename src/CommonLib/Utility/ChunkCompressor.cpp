// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#include <CommonLib/Utility/ChunkCompressor.hpp>
#include <CommonLib/Utility/BinaryCompressor.hpp>
#include <NazaraUtils/Endianness.hpp>
#include <fmt/format.h>
#include <cstring>

namespace tsom
{
	constexpr unsigned int s_chunkVersion = 1;

	Nz::UInt32 ChunkCompressor::Compress(std::span<const Nz::UInt8> chunkData, std::vector<Nz::UInt8>& compressorData)
	{
		Nz::UInt32 decompressedSize = Nz::SafeCaster(chunkData.size());

		BinaryCompressor& binaryCompressor = BinaryCompressor::GetThreadCompressor();
		std::optional compressedDataOpt = binaryCompressor.Compress(chunkData.data(), chunkData.size());
		if NAZARA_UNLIKELY(!compressedDataOpt)
			throw std::runtime_error("chunk compression failed");

		std::span<Nz::UInt8>& compressedData = *compressedDataOpt;

		compressorData.resize(sizeof(Nz::UInt32) + compressedData.size());

		decompressedSize = Nz::HostToLittleEndian(decompressedSize);
		std::memcpy(&compressorData[0], &decompressedSize, sizeof(decompressedSize));
		std::memcpy(&compressorData[sizeof(decompressedSize)], &compressedData[0], compressedData.size());

		return s_chunkVersion;
	}

	void ChunkCompressor::Decompress(Nz::UInt32 version, std::span<const Nz::UInt8> compressedData, std::vector<Nz::UInt8>& decompressedData)
	{
		if (version != s_chunkVersion)
			throw std::runtime_error(fmt::format("unhandled version {}", version));

		// Chunk data has decompressedSize first
		Nz::UInt32 decompressedSize;
		std::memcpy(&decompressedSize, &compressedData[0], sizeof(decompressedSize));
		decompressedSize = Nz::LittleEndianToHost(decompressedSize);

		BinaryCompressor& binaryCompressor = BinaryCompressor::GetThreadCompressor();

		decompressedData.resize(decompressedSize);
		std::optional compressedDataOpt = binaryCompressor.Decompress(compressedData.data() + sizeof(decompressedSize), compressedData.size() - sizeof(decompressedSize), decompressedData.data(), decompressedData.size());
		if (!compressedDataOpt)
			throw std::runtime_error("chunk decompression failed");

		if (*compressedDataOpt != decompressedSize)
			throw std::runtime_error("chunk decompression failed (corrupt size)");
	}
}
