// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#pragma once

#ifndef TSOM_COMMONLIB_CHUNK_HPP
#define TSOM_COMMONLIB_CHUNK_HPP

#include <CommonLib/Export.hpp>
#include <CommonLib/BlockIndex.hpp>
#include <CommonLib/Direction.hpp>
#include <CommonLib/InternalConstants.hpp>
#include <NazaraUtils/Bitset.hpp>
#include <NazaraUtils/EnumArray.hpp>
#include <NazaraUtils/FixedVector.hpp>
#include <NazaraUtils/FunctionRef.hpp>
#include <NazaraUtils/Signal.hpp>
#include <NazaraUtils/SparsePtr.hpp>
#include <array>
#include <memory>
#include <optional>
#include <shared_mutex>
#include <span>
#include <vector>

namespace Nz
{
	class ByteStream;
	class Collider3D;
	struct VertexStruct_XYZ_Color_UV;
}

namespace tsom
{
	class BlockLibrary;
	class ChunkContainer;

	using BlockIndices = Nz::Vector3i32;
	using ChunkIndices = Nz::Vector3i32;

	enum class ChunkFlag
	{
		PlayerModified, //< Chunk modified by a player
		SaveToDatabase, //< Chunk pending a save to the database
		Uninitialized,  //< Chunk was never reset

		Max = Uninitialized
	};

	constexpr bool EnableEnumAsNzFlags(ChunkFlag) { return true; }

	using ChunkFlags = Nz::Flags<ChunkFlag>;

	class TSOM_COMMONLIB_API Chunk : public std::enable_shared_from_this<Chunk>
	{
		public:
			struct ColliderData;
			struct Layer;
			struct HitBlock;
			struct VertexAttributes;

			inline Chunk(ChunkContainer& owner, const ChunkIndices& indices, const Nz::Vector3ui& size, float blockSize);
			Chunk(const Chunk&) = delete;
			Chunk(Chunk&&) = delete;
			virtual ~Chunk();

			inline void BeginBatchUpdate();

			virtual std::pair<std::shared_ptr<Nz::Collider3D>, Nz::Vector3f> BuildBlockCollider(const Nz::Vector3ui& blockIndices, float scale = 1.f) const = 0;
			virtual ColliderData BuildCollider(std::size_t layerIndex, bool buildDynamicCollider) const = 0;
			virtual void BuildMesh(std::size_t layerIndex, std::vector<Nz::UInt32>& indices, const Nz::Vector3f& center, const Nz::FunctionRef<VertexAttributes(const Nz::Vector3ui& blockIndices, Direction direction)>& addFace) const = 0;

			inline void ClearContent();

			inline void ClearFlags(ChunkFlags flags);

			virtual Nz::EnumArray<Nz::BoxCorner, Nz::Vector3f> ComputeBlockCorners(const Nz::Vector3ui& indices) const;
			virtual std::optional<Nz::Vector3ui> ComputeCoordinates(const Nz::Vector3f& position) const = 0;
			virtual std::optional<HitBlock> ComputeHitCoordinates(const Nz::Vector3f& hitPos, const Nz::Vector3f& hitNormal, const Nz::Collider3D& collider, std::uint32_t hitSubshapeId) const = 0;

			virtual void Deserialize(Nz::ByteStream& byteStream);

			inline void EndBatchUpdate();

			inline std::span<const std::size_t> GetActiveLayers() const;
			inline Nz::UInt32 GetActiveLayerMask() const;
			inline const Nz::Bitset<Nz::UInt64>& GetCollisionCellMask(std::size_t layerIndex) const;
			inline unsigned int GetBlockLocalIndex(const Nz::Vector3ui& indices) const;
			inline Nz::Vector3ui GetBlockLocalIndices(unsigned int blockIndex) const;
			inline BlockIndex GetBlockContent(unsigned int blockIndex) const;
			inline BlockIndex GetBlockContent(const Nz::Vector3ui& indices) const;
			inline std::size_t GetBlockCount() const;
			inline Nz::UInt16 GetBlockCount(std::size_t blockIndex) const;
			inline float GetBlockSize() const;
			inline ChunkContainer& GetContainer();
			inline const ChunkContainer& GetContainer() const;
			inline const BlockIndex* GetContent() const;
			inline ChunkFlags GetFlags() const;
			inline const ChunkIndices& GetIndices() const;
			inline const Nz::Vector3ui& GetSize() const;
			inline DirectionMask GetVisibilityMask() const;

			inline bool HasContent() const;
			inline bool HasFlags(ChunkFlags flags) const;
			inline bool HasPerFaceCollisions() const;

			inline bool IsLayerRegistered(std::size_t layerIndex) const;

			inline void LockRead() const;
			inline void LockWrite();

			template<typename F> void Reset(F&& func);

			virtual void Serialize(Nz::ByteStream& byteStream) const;
			inline void SetFlags(ChunkFlags flags);

			inline bool TryLockRead() const;
			inline bool TryLockWrite();

			inline void UnlockRead() const;
			inline void UnlockWrite();

			void UpdateBlock(const Nz::Vector3ui& indices, BlockIndex cellType);

			Chunk& operator=(const Chunk&) = delete;
			Chunk& operator=(Chunk&&) = delete;

			NazaraSignal(OnBlockUpdated, Chunk* /*emitter*/, const Nz::Vector3ui& /*indices*/, BlockIndex /*oldBlock*/, BlockIndex /*newBlock*/, std::size_t /*prevLayerIndex*/, std::size_t /*newLayerIndex*/);
			NazaraSignal(OnClear, Chunk* /*emitter*/, Nz::UInt32 /*previousActiveLayerMask*/);
			NazaraSignal(OnLayerRegistered, Chunk* /*emitter*/, std::size_t /*layerIndex*/);
			NazaraSignal(OnLayerUnregistered, Chunk* /*emitter*/, std::size_t /*layerIndex*/);
			NazaraSignal(OnReset, Chunk* /*emitter*/, Nz::UInt32 /*activeLayerMask*/);
			NazaraSignal(OnVisibilityMaskUpdated, Chunk* /*emitter*/, DirectionMask /*oldVisibilityMask*/, DirectionMask /*newVisibilityMask*/);

			struct ColliderData
			{
				std::shared_ptr<Nz::Collider3D> dynamicCollider;
				std::shared_ptr<Nz::Collider3D> complexCollider;
			};

			struct Layer
			{
				Nz::Bitset<Nz::UInt64> collisionCellMasks;
				std::size_t blockCount = 0; //< Number of blocks on this layer
			};

			struct HitBlock
			{
				Direction direction;
				Nz::Vector3ui blockIndices;
			};

			struct VertexAttributes
			{
				Nz::UInt32 firstIndex;
				Nz::SparsePtr<Nz::Vector3f> position;
				Nz::SparsePtr<Nz::Vector3f> normal;
				Nz::SparsePtr<Nz::UInt32> blockIndex;
			};

		protected:
			void ClearContent(Nz::UInt32 previousLayerMask);
			void OnChunkReset(Nz::UInt32 previousLayerMask);
			inline void PrepareForContent();
			void RebuildVisibilityMask();
			inline void RegisterLayer(std::size_t layerIndex);
			inline void SetPerFaceCollision();
			inline void UnregisterLayer(std::size_t layerIndex);

			mutable std::shared_mutex m_mutex;
			std::array<std::optional<Layer>, Constants::MaxChunkLayerCount> m_layers;
			std::vector<BlockIndex> m_blocks;
			std::vector<Nz::UInt16> m_blockTypeCount;
			Nz::EnumArray<Direction, Nz::UInt16> m_directionHoleCount;
			Nz::FixedVector<std::size_t, Constants::MaxChunkLayerCount> m_activeLayers;
			Nz::Vector3ui m_size;
			ChunkFlags m_flags;
			ChunkIndices m_indices;
			DirectionMask m_visibilityMask;
			ChunkContainer& m_owner;
			bool m_hasPerFaceCollision;
			bool m_isBatchUpdating;
			float m_blockSize;
	};
}

#include <CommonLib/Chunk.inl>

#endif // TSOM_COMMONLIB_CHUNK_HPP
