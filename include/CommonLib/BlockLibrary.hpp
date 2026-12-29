// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#pragma once

#ifndef TSOM_COMMONLIB_BLOCKLIBRARY_HPP
#define TSOM_COMMONLIB_BLOCKLIBRARY_HPP

#include <CommonLib/Export.hpp>
#include <CommonLib/BlockIndex.hpp>
#include <CommonLib/Direction.hpp>
#include <CommonLib/PhysicsConstants.hpp>
#include <CommonLib/SurfaceType.hpp>
#include <NazaraUtils/EnumArray.hpp>
#include <NazaraUtils/FunctionRef.hpp>
#include <tsl/hopscotch_map.h>
#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace tsom
{
	class TSOM_COMMONLIB_API BlockLibrary
	{
		public:
			struct BlockData;
			struct BlockInfo;
			struct LayerData;
			struct LayerInfo;

			inline BlockLibrary();
			BlockLibrary(const BlockLibrary&) = delete;
			BlockLibrary(BlockLibrary&&) = delete;
			~BlockLibrary() = default;

			inline void Clear();

			inline const BlockData& GetBlockData(BlockIndex blockIndex) const;
			inline BlockIndex GetBlockIndex(std::string_view blockName) const;
			inline const std::vector<BlockData>& GetBlocks() const;
			void GetChunkIndices(Nz::UInt32 faceCount, Nz::FunctionRef<void(std::shared_ptr<const Nz::UInt32[]>)> callback) const;
			inline const LayerData& GetLayerData(std::size_t layerIndex) const;
			inline bool IsValidBlock(BlockIndex blockIndex) const;
			inline bool IsValidLayer(std::size_t layerIndex) const;

			virtual bool LoadFromString(std::string_view content, bool merge = false);

			BlockIndex RegisterBlock(std::string name, BlockInfo blockInfo);
			std::size_t RegisterLayer(std::string name, LayerInfo layerInfo);

			struct CommonBlockData
			{
				std::string basePath;
				SurfaceType surfaceType = SurfaceType::Dirt;
				bool hasCollisions = true;
				bool isDoubleSided = false;
				bool isTransparent = false;
				float density = 1.0f;
				float metalness = 0.0f; //< Used if texture is not available
				float permeability = 0.f;
				float roughness = 1.0f; //< Used if texture is not available
				float smoothness = 0.0f;
			};

			struct BlockInfo : CommonBlockData
			{
				std::string_view layerName = "default";
			};

			struct BlockData : CommonBlockData
			{
				std::size_t layerIndex;
				std::string name;
			};

			struct PhysicsLayer
			{
				Nz::PhysObjectLayer3D layer;
			};

			struct CommonLayerData
			{
				bool isBlended;
				bool isFluid = false;
				bool isPhysicsTrigger = false;
				int renderLayer = 0;
			};

			struct LayerInfo : CommonLayerData
			{
				PhysicsLayer physicsLayer = PhysicsLayer { Constants::ObjectLayerStatic };
			};

			struct LayerData : CommonLayerData
			{
				std::string name;
				Nz::PhysObjectLayer3D physicsLayer;
			};

			BlockLibrary& operator=(const BlockLibrary&) = delete;
			BlockLibrary& operator=(BlockLibrary&&) = delete;

		protected:
			tsl::hopscotch_map<std::string /*name*/, BlockIndex /*blockIndex*/, std::hash<std::string_view>, std::equal_to<>> m_blockIndices;
			tsl::hopscotch_map<std::string /*name*/, std::size_t /*layerIndex*/, std::hash<std::string_view>, std::equal_to<>> m_layerIndices;
			std::vector<BlockData> m_blocks;
			std::vector<LayerData> m_layers;
			mutable std::atomic_flag m_isRebuildingChunkIndices;
			mutable std::atomic_uint32_t m_chunkIndicesCount;
			mutable std::mutex m_chunkIndicesMutex;
			mutable std::shared_ptr<const Nz::UInt32[]> m_chunkIndices;
	};
}

#include <CommonLib/BlockLibrary.inl>

#endif // TSOM_COMMONLIB_BLOCKLIBRARY_HPP
