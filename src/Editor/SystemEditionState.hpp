// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#pragma once

#ifndef TSOM_EDITOR_SYSTEMEDITIONSTATE_HPP
#define TSOM_EDITOR_SYSTEMEDITIONSTATE_HPP

#include <CommonLib/Chunk.hpp>
#include <CommonLib/ChunkGenerator.hpp>
#include <CommonLib/ChunkProcessorLibrary.hpp>
#include <CommonLib/EntityProperties.hpp>
#include <CommonLib/EntityRegistry.hpp>
#include <Editor/FullPlanetDatabase.hpp>
#include <Editor/Actions/EditorActionBase.hpp>
#include <ServerLib/Database/ServerDatabase.hpp>
#include <Nazara/Core/Time.hpp>
#include <Nazara/Math/EulerAngles.hpp>
#include <Nazara/Platform/WindowEventHandler.hpp>
#include <NazaraUtils/Prerequisites.hpp>
#include <NazaraUtils/Signal.hpp>
#include <entt/entt.hpp>
#include <tsl/ordered_map.h>
#include <memory>
#include <unordered_map>
#include <vector>

namespace Nz
{
	class ApplicationBase;
	class EnttWorld;
	class RenderTarget;
	class ScriptableFrameGraph;
}

namespace tsom
{
	class ChunkContainer;
	class ClientBlockLibrary;
	class ConfigFile;

	class SystemEditionState
	{
		public:
			struct PlanetEntry;
			enum class PlanetDataState;
			enum class PlanetInvalidation;
			enum class PlanetGeneratorInvalidation;

			SystemEditionState(Nz::ApplicationBase& app, ConfigFile& configFile, Nz::EnttWorld& world, Nz::Window& window, ClientBlockLibrary& blockLibrary, std::shared_ptr<const Nz::RenderTarget> renderTarget, ServerDatabase&& database);
			SystemEditionState(const SystemEditionState&) = delete;
			SystemEditionState(SystemEditionState&&) = delete;
			~SystemEditionState();

			void HandleMainMenu();

			void Redo();
			void Save();
			void Undo();

			void Update(Nz::Time elapsedTime);

			// CRUD
			void AddPlanet(FullPlanetDatabase&& fullPlanetData);
			std::size_t AddPlanetGenerator(Nz::Uuid planetUuid, Database::PlanetGenerator&& generatorData = Database::PlanetGenerator{});
			void AddPlanetGenerator(Nz::Uuid planetUuid, std::size_t generatorIndex, Database::PlanetGenerator&& generatorData = Database::PlanetGenerator{});

			void RemovePlanet(Nz::Uuid planetUuid);
			void RemovePlanet(Nz::Uuid planetUuid, Nz::FunctionRef<void(FullPlanetDatabase&& planetGeneratorEntry)> callback);
			void RemovePlanetGenerator(Nz::Uuid planetUuid, std::size_t generatorIndex, Nz::FunctionRef<void(Database::PlanetGenerator&& planetGeneratorEntry)> callback = nullptr);

			void SwapPlanetGenerators(Nz::Uuid planetUuid, std::size_t generatorIndex1, std::size_t generatorIndex2);

			void UpdatePlanet(Nz::Uuid planetUuid, Nz::FunctionRef<PlanetInvalidation(Database::Planet& planetEntry)> callback);
			void UpdatePlanetGenerator(Nz::Uuid planetUuid, std::size_t generatorIndex, Nz::FunctionRef<PlanetGeneratorInvalidation(Database::PlanetGenerator& planetGeneratorEntry)> callback);

			SystemEditionState& operator=(const SystemEditionState&) = delete;
			SystemEditionState& operator=(SystemEditionState&&) = delete;

			static constexpr Nz::UInt32 InvalidPlanet = Nz::MaxValue();

			enum class PlanetDataState
			{
				UpToDate,

				Created,
				Deleted,
				Updated
			};

			enum class PlanetGeneratorInvalidation
			{
				Label,
				Properties,
				Script
			};

			enum class PlanetInvalidation
			{
				ChunkCount,
				Name,
				Properties,
				Transform
			};

			struct PlanetEntry
			{
				struct GeneratorEntry
				{
					Database::PlanetGenerator generatorData;
					std::unordered_map<std::string, EntityProperty> propertyValues;
					bool reloadProperties = true;
				};

				std::shared_ptr<ChunkGenerator::ProgressMonitor> generatorMonitor;
				std::vector<GeneratorEntry> planetGenerators;
				entt::handle entity;
				Database::Planet planetData;
				PlanetDataState dataState = PlanetDataState::UpToDate;
				bool generatorDirty = false;
				bool saveChunks = false;
			};

		private:
			void GeneratePlanet(ChunkContainer& chunkContainer, PlanetEntry& planetEntry, bool overwriteContent);
			void InputText(const char* label, const std::string& value, Nz::FunctionRef<void(const std::string&)> finishedCallback);
			void LoadFromDatabase();
			void ReloadChunkProcessorScripts();
			template<typename T, typename... Args> void PushAction(Args&&... args);
			void SetupCamera();
			void SetupEntityRegistry();
			void SetupSunlight();
			void SetupSkybox();
			void UpdateCamera(Nz::Time elapsedTime);
			void UpdateGraphicsSettings(bool applyPipeline);
			void UpdateSunAndAtmospheres();

			NazaraSlot(Nz::WindowEventHandler, OnKeyPressed, m_onKeyPressedSlot);
			NazaraSlot(Nz::WindowEventHandler, OnMouseButtonPressed, m_onMouseButtonPressedSlot);
			NazaraSlot(Nz::WindowEventHandler, OnMouseButtonReleased, m_onMouseButtonReleasedSlot);
			NazaraSlot(Nz::WindowEventHandler, OnMouseMoved, m_onMouseMovedSlot);
			NazaraSlot(Nz::WindowEventHandler, OnMouseWheelMoved, m_onMouseWheelMovedSlot);

			struct GraphicsSettings
			{
				bool isBloomEnabled = true;
			};

			struct SelectedEntityData
			{
				Nz::Uuid selectedPlanetUuid; //< Turn into enum + uuid later
			};

			struct TextShadowCopy
			{
				std::string stringBuffer;
				unsigned int activatedId = 0;
			};

			std::optional<SelectedEntityData> m_selectedEntity;
			std::shared_ptr<const Nz::RenderTarget> m_renderTarget;
			std::shared_ptr<Nz::ScriptableFrameGraph> m_frameGraph;
			std::vector<std::unique_ptr<EditorActionBase>> m_actionStack;
			std::vector<std::unique_ptr<EditorActionBase>> m_redoStack;
			tsl::ordered_map<Nz::Uuid, PlanetEntry> m_planets;
			Nz::EulerAnglesf m_cameraRotation;
			Nz::Signal<long long>::ConnectionGuard m_onGraphicsSunShadowMapSizeUpdatedSlot;
			Nz::UInt32 m_actionIndex;
			entt::handle m_camera3D;
			entt::handle m_rootEntity;
			entt::handle m_sunLightEntity;
			entt::handle m_skyboxEntity;
			EntityRegistry m_entityRegistry;
			GraphicsSettings m_graphicsSettings;
			ServerDatabase m_serverDatabase;
			TextShadowCopy m_textShadowCopy;
			Nz::ApplicationBase& m_app;
			Nz::EnttWorld& m_world;
			Nz::Window& m_window;
			ClientBlockLibrary& m_blockLibrary;
			ConfigFile& m_config;
			bool m_isMovingCamera;
			float m_cameraSpeed;
	};
}

#include <Editor/SystemEditionState.inl>

#endif // TSOM_EDITOR_SYSTEMEDITIONSTATE_HPP
