// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#pragma once

#ifndef TSOM_SERVERLIB_SERVERPLANETENVIRONMENT_HPP
#define TSOM_SERVERLIB_SERVERPLANETENVIRONMENT_HPP

#include <ServerLib/Export.hpp>
#include <CommonLib/Chunk.hpp>
#include <CommonLib/EntityProperties.hpp>
#include <ServerLib/ServerAtmosphere.hpp>
#include <ServerLib/ServerEnvironment.hpp>
#include <nlohmann/json_fwd.hpp>
#include <tsl/hopscotch_map.h>
#include <tsl/ordered_map.h>
#include <atomic>
#include <filesystem>
#include <mutex>
#include <optional>
#include <queue>

namespace tsom
{
	class ChunkEntities;
	class ChunkGenerator;
	class Planet;
	class ServerDatabase;

	class TSOM_SERVERLIB_API ServerPlanetEnvironment final : public ServerEnvironment
	{
		public:
			ServerPlanetEnvironment(ServerInstance& serverInstance, std::string name, std::shared_ptr<const ChunkGenerator> chunkGenerator, const Nz::Vector3d& position, const Nz::Vector3ui& chunkCount, std::string_view planetType, std::vector<EntityProperty>&& properties);
			ServerPlanetEnvironment(ServerInstance& serverInstance, Nz::UInt32 databaseId, std::string name, const Nz::Vector3d& position, const Nz::Vector3ui& chunkCount, std::string_view planetType, std::vector<EntityProperty>&& properties);
			ServerPlanetEnvironment(const ServerPlanetEnvironment&) = delete;
			ServerPlanetEnvironment(ServerPlanetEnvironment&&) = delete;
			~ServerPlanetEnvironment();

			Nz::Boxf ComputeBoundingBox() const override;

			entt::handle CreateEntity() override;

			void ForEachAtmosphere(Nz::FunctionRef<void(ServerAtmosphere*)> callback) override;
			void ForEachAtmosphere(Nz::FunctionRef<void(const ServerAtmosphere*)> callback) const override;

			ChunkContainer* GetChunkContainer() override;
			const ChunkContainer* GetChunkContainer() const override;
			inline std::optional<Nz::UInt32> GetDatabaseId() const;
			const GravityController* GetGravityController() const override;
			inline const std::string& GetName() const;
			Planet& GetPlanet();
			const Planet& GetPlanet() const;
			inline entt::handle GetPlanetEntity() const;
			inline const Nz::Vector3d& GetPlanetPosition() const;

			void OnSave() override;
			void OnTick(Nz::Time elapsedTime) override;

			Nz::Vector3d ToGlobalDirection(const Nz::Vector3d& localDirection) const override;
			Nz::Vector3d ToGlobalPosition(const Nz::Vector3d& localPosition) const override;

			void Update() override;

			ServerPlanetEnvironment& operator=(const ServerPlanetEnvironment&) = delete;
			ServerPlanetEnvironment& operator=(ServerPlanetEnvironment&&) = delete;

		private:
			ServerAtmosphere* GetFallbackAtmosphereAtPosition(const Nz::Vector3f& position) override;
			void LoadChunksFromDatabase();
			void LoadEntitiesFromDatabase(ServerDatabase& serverDatabase);
			void LoadGeneratorFromDatabase(ServerDatabase& serverDatabase);
			void UpdateChunkLoading();
			void UpdateEnvironmentSwitch();

			struct ChunkLoadingData
			{
				Nz::Vector3ui chunkCount;
				std::atomic_uint chunkLoadingCount;
				std::mutex mutex;
				std::shared_ptr<Planet> planet;
				tsl::hopscotch_map<ChunkIndices, bool> visitedChunks;
				std::unordered_set<ChunkIndices /*chunkIndex*/> generatedChunks;
				std::vector<ChunkIndices> remainingChunks;

				void HandleChunkLoaded(const ChunkIndices& chunkIndices, DirectionMask visibilityMask);
			};

			ServerAtmosphere m_atmosphere;
			std::filesystem::path m_savePath;
			std::optional<Nz::UInt32> m_databaseId;
			std::shared_ptr<const ChunkGenerator> m_chunkGenerator;
			std::shared_ptr<ChunkLoadingData> m_chunkLoadingData;
			std::string m_name;
			std::unordered_set<ChunkIndices /*chunkIndex*/> m_dirtyChunks;
			std::unordered_map<std::string, EntityProperty> m_planetProperties;
			entt::handle m_planetEntity;
			Nz::Vector3d m_planetPosition;
			Nz::Vector3ui m_chunkCount;
	};
}

#include <ServerLib/ServerPlanetEnvironment.inl>

#endif // TSOM_SERVERLIB_SERVERPLANETENVIRONMENT_HPP
