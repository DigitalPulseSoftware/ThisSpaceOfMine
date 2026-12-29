// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#include <CommonLib/BlockLibrary.hpp>
#include <CommonLib/PhysicsConstants.hpp>
#include <NazaraUtils/Algorithm.hpp>
#include <NazaraUtils/CallOnExit.hpp>
#include <fmt/format.h>
#include <frozen/string.h>
#include <frozen/unordered_map.h>
#include <nlohmann/json.hpp>

namespace tsom
{
	namespace
	{
		static constexpr auto s_objectLayers = frozen::make_unordered_map<frozen::string, Nz::UInt16>({
			{ "Dynamic", tsom::Constants::ObjectLayerDynamic },
			{ "DynamicNoCollision", tsom::Constants::ObjectLayerDynamicNoCollision },
			{ "DynamicNoPlayer", tsom::Constants::ObjectLayerDynamicNoPlayer },
			{ "DynamicTrigger", tsom::Constants::ObjectLayerDynamicTrigger },
			{ "Player", tsom::Constants::ObjectLayerPlayer },
			{ "PlayerOnlyTrigger", tsom::Constants::ObjectLayerPlayerOnlyTrigger },
			{ "Static", tsom::Constants::ObjectLayerStatic },
			{ "StaticNoPlayer", tsom::Constants::ObjectLayerStaticNoPlayer },
			{ "StaticTrigger", tsom::Constants::ObjectLayerStaticTrigger },
			{ "StaticWater", tsom::Constants::ObjectLayerStaticWater }
		});
	}
}

namespace nlohmann
{
	template<typename BasicJsonType>
	void from_json(const BasicJsonType& j, tsom::BlockLibrary::PhysicsLayer& layerContainer)
	{
		const std::string& layerName = j;

		if (auto it = tsom::s_objectLayers.find(frozen::string(layerName)); it != tsom::s_objectLayers.end())
			layerContainer.layer = it->second;
		else
			throw std::runtime_error(fmt::format("invalid physics layer \"{}\"", layerName));
	}

	NLOHMANN_JSON_SERIALIZE_ENUM(tsom::SurfaceType, {
		{tsom::SurfaceType::Dirt,  "dirt"},
		{tsom::SurfaceType::Grass, "grass"},
		{tsom::SurfaceType::Metal, "metal"}
	});

	NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(tsom::BlockLibrary::BlockInfo, \
		layerName, basePath, hasCollisions, isDoubleSided, \
		isTransparent, density, metalness, permeability, \
		roughness, smoothness, surfaceType
	);

	NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(tsom::BlockLibrary::LayerInfo, \
		physicsLayer, isBlended, isFluid, isPhysicsTrigger, renderLayer
	);
}

namespace tsom
{
	void BlockLibrary::GetChunkIndices(Nz::UInt32 faceCount, Nz::FunctionRef<void(std::shared_ptr<const Nz::UInt32[]>)> callback) const
	{
		// FIXME: I'm not sure this method belongs here
		NazaraAssertMsg(faceCount <= (1u << 29), "too many faces");
		Nz::UInt32 requiredIndices = faceCount * 6;

		while (requiredIndices > m_chunkIndicesCount)
		{
			if (!m_isRebuildingChunkIndices.test_and_set(std::memory_order_acquire))
			{
				// lock acquired, rebuild chunk indices

				NAZARA_DEFER({
					// Release lock and waiting threads
					m_isRebuildingChunkIndices.clear(std::memory_order_release);
					m_isRebuildingChunkIndices.notify_all();
				});

				// Double-check the indices count as it may have changed before taking the lock
				Nz::UInt32 oldChunkIndices = m_chunkIndicesCount.load(std::memory_order_relaxed);
				if (requiredIndices > oldChunkIndices)
				{
					Nz::UInt32 oldFaceCount = oldChunkIndices / 6;
					Nz::UInt32 newFaceCount = Nz::GetNearestPowerOfTwo(faceCount);

					std::shared_ptr<Nz::UInt32[]> chunkIndices = std::make_shared_for_overwrite<Nz::UInt32[]>(newFaceCount * 6);
					if (oldChunkIndices > 0)
					{
						std::lock_guard lock(m_chunkIndicesMutex);
						std::memcpy(chunkIndices.get(), m_chunkIndices.get(), oldChunkIndices * sizeof(Nz::UInt32));
					}

					for (Nz::UInt32 faceIndex = oldFaceCount; faceIndex < newFaceCount; ++faceIndex)
					{
						chunkIndices[faceIndex * 6 + 0] = faceIndex * 4 + 0;
						chunkIndices[faceIndex * 6 + 1] = faceIndex * 4 + 2;
						chunkIndices[faceIndex * 6 + 2] = faceIndex * 4 + 1;

						chunkIndices[faceIndex * 6 + 3] = faceIndex * 4 + 1;
						chunkIndices[faceIndex * 6 + 4] = faceIndex * 4 + 2;
						chunkIndices[faceIndex * 6 + 5] = faceIndex * 4 + 3;
					}

					// Set chunk indices before chunk count as another thread could try to use it after checking it has enough indices
					std::lock_guard lock(m_chunkIndicesMutex);
					m_chunkIndices = std::move(chunkIndices);
					m_chunkIndicesCount.store(newFaceCount * 6, std::memory_order_release);
				}
			}
			else
			{
				// Wait until lock is released
				m_isRebuildingChunkIndices.wait(true, std::memory_order_relaxed);
			}
		}

		// note: m_chunkIndices may have been replaced since our check but since it can only grow this isn't an issue
		std::shared_ptr<const Nz::UInt32[]> chunkIndices;
		{
			std::lock_guard lock(m_chunkIndicesMutex);
			chunkIndices = m_chunkIndices;
		}
		callback(chunkIndices);
	}

	bool BlockLibrary::LoadFromString(std::string_view content, bool merge)
	{
		nlohmann::ordered_json doc = nlohmann::ordered_json::parse(content);

		if (!merge)
			Clear();

		for (const auto& [layerName, layerEntryDoc] : doc["layers"].items())
			RegisterLayer(layerName, layerEntryDoc);

		for (const auto& [blockName, blockEntryDoc] : doc["blocks"].items())
			RegisterBlock(blockName, blockEntryDoc);

		return true;
	}

	BlockIndex BlockLibrary::RegisterBlock(std::string name, BlockInfo blockInfo)
	{
		BlockIndex blockIndex = Nz::SafeCast<BlockIndex>(m_blocks.size());

		auto& blockData = m_blocks.emplace_back();
		static_cast<CommonBlockData&>(blockData) = std::move(blockInfo);
		blockData.name = name;

		auto it = m_layerIndices.find(blockInfo.layerName);
		NazaraAssertMsg(it != m_layerIndices.end(), "Invalid layer %s", blockInfo.layerName.data());
		blockData.layerIndex = Nz::SafeCaster(it->second);

		assert(!m_blockIndices.contains(name));
		m_blockIndices.emplace(std::move(name), blockIndex);

		return blockIndex;
	}

	std::size_t BlockLibrary::RegisterLayer(std::string name, LayerInfo layerInfo)
	{
		std::size_t layerIndex = m_layers.size();

		auto& layerData = m_layers.emplace_back();
		static_cast<CommonLayerData&>(layerData) = std::move(layerInfo);
		layerData.name = name;

		assert(!m_layerIndices.contains(name));
		m_layerIndices.emplace(std::move(name), layerIndex);

		return layerIndex;
	}
}
