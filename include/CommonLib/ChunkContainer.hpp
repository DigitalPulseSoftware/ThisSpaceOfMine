// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#pragma once

#ifndef TSOM_COMMONLIB_CHUNKCONTAINER_HPP
#define TSOM_COMMONLIB_CHUNKCONTAINER_HPP

#include <CommonLib/Export.hpp>
#include <CommonLib/Chunk.hpp>
#include <Nazara/Math/Box.hpp>
#include <Nazara/Math/Vector3.hpp>
#include <NazaraUtils/FunctionRef.hpp>
#include <NazaraUtils/Signal.hpp>
#include <memory>

namespace tsom
{
	class TSOM_COMMONLIB_API ChunkContainer : public std::enable_shared_from_this<ChunkContainer>
	{
		public:
			inline ChunkContainer(const BlockLibrary& blockLibrary, float tileSize);
			ChunkContainer(const ChunkContainer&) = delete;
			ChunkContainer(ChunkContainer&&) = delete;
			virtual ~ChunkContainer();

			virtual Chunk& AddChunk(const ChunkIndices& indices, const Nz::FunctionRef<void(BlockIndex* blocks)>& initCallback = nullptr) = 0;
			void AddChunks(const Nz::Vector3ui& chunkCount);

			virtual void ClearChunks() = 0;

			virtual void ForEachChunk(Nz::FunctionRef<void(const ChunkIndices& chunkIndices, Chunk& chunk)> callback) = 0;
			virtual void ForEachChunk(Nz::FunctionRef<void(const ChunkIndices& chunkIndices, const Chunk& chunk)> callback) const = 0;

			inline BlockIndices GetBlockIndices(const ChunkIndices& chunkIndices, const Nz::Vector3ui& indices) const;
			inline const BlockLibrary& GetBlockLibrary() const;
			virtual Nz::Vector3f GetCenter() const = 0;
			virtual Chunk* GetChunk(const ChunkIndices& chunkIndices) = 0;
			virtual const Chunk* GetChunk(const ChunkIndices& chunkIndex) const = 0;
			virtual std::size_t GetChunkCount() const = 0;
			inline ChunkIndices GetChunkIndicesByBlockIndices(const BlockIndices& indices, Nz::Vector3ui* localIndices = nullptr) const;
			inline ChunkIndices GetChunkIndicesByPosition(const Nz::Vector3f& position) const;
			inline const Nz::Vector3f& GetChunkOffset() const;
			inline Nz::Vector3f GetChunkPosition(const ChunkIndices& indices) const;
			inline float GetTileSize() const;

			virtual void RemoveChunk(const ChunkIndices& indices) = 0;

			void UpdateBlockInBoundingBox(const Nz::Boxf& box, std::string_view blockName);

			ChunkContainer& operator=(const ChunkContainer&) = delete;
			ChunkContainer& operator=(ChunkContainer&&) = delete;

			static constexpr unsigned int ChunkSize = 32;

			NazaraSignal(OnChunkLayerAdded, ChunkContainer* /*planet*/, Chunk* /*chunk*/, std::size_t /*layerIndex*/);
			NazaraSignal(OnChunkLayerRemove, ChunkContainer* /*planet*/, Chunk* /*chunk*/, std::size_t /*layerIndex*/);
			NazaraSignal(OnChunkAdded, ChunkContainer* /*planet*/, Chunk* /*chunk*/);
			NazaraSignal(OnChunkRemove, ChunkContainer* /*planet*/, Chunk* /*chunk*/);
			NazaraSignal(OnChunkUpdated, ChunkContainer* /*planet*/, Chunk* /*chunk*/, NeighborChunkMask /*neighborMask*/, Nz::UInt32 /*layerMask*/);

		protected:
			const BlockLibrary& m_blockLibrary;
			Nz::Vector3f m_chunkOffset;
			float m_tileSize;
	};
}

#include <CommonLib/ChunkContainer.inl>

#endif // TSOM_COMMONLIB_CHUNKCONTAINER_HPP
