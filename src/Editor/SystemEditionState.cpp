// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#include <Editor/SystemEditionState.hpp>
#include <ClientLib/ClientAssetLibraryAppComponent.hpp>
#include <ClientLib/ClientBlockLibrary.hpp>
#include <ClientLib/ClientConfigs.hpp>
#include <ClientLib/RenderConstants.hpp>
#include <ClientLib/Entities/ClientChunkClassLibrary.hpp>
#include <ClientLib/Entities/ClientEntityClassLibrary.hpp>
#include <CommonLib/AtmosphereScattering.hpp>
#include <CommonLib/ChunkLock.hpp>
#include <CommonLib/ConfigFile.hpp>
#include <CommonLib/Planet.hpp>
#include <CommonLib/ScriptedChunkProcessor.hpp>
#include <CommonLib/Components/ClassInstanceComponent.hpp>
#include <CommonLib/Components/EntityOwnerComponent.hpp>
#include <CommonLib/Components/PlanetComponent.hpp>
#include <CommonLib/Utility/BinaryCompressor.hpp>
#include <CommonLib/Utility/ChunkCompressor.hpp>
#include <Editor/Actions/GeneratorActions.hpp>
#include <Editor/Actions/PlanetActions.hpp>
#include <ServerLib/ChunkProcessorLibraryAppComponent.hpp>
#include <Nazara/Core/ApplicationBase.hpp>
#include <Nazara/Core/ByteStream.hpp>
#include <Nazara/Core/EnttWorld.hpp>
#include <Nazara/Core/FilesystemAppComponent.hpp>
#include <Nazara/Core/TaskSchedulerAppComponent.hpp>
#include <Nazara/Core/Components/DisabledComponent.hpp>
#include <Nazara/Core/Components/NodeComponent.hpp>
#include <Nazara/Graphics/DirectionalLight.hpp>
#include <Nazara/Graphics/Graphics.hpp>
#include <Nazara/Graphics/Components/CameraComponent.hpp>
#include <Nazara/Graphics/Components/GraphicsComponent.hpp>
#include <Nazara/Graphics/Components/LightComponent.hpp>
#include <Nazara/Graphics/Plugins/ScriptableFrameGraph.hpp>
#include <Nazara/Platform/Keyboard.hpp>
#include <Nazara/Platform/Window.hpp>
#include <Nazara/Platform/WindowEventHandler.hpp>
#include <imgui.h>
#include <imgui_stdlib.h>
#include <fmt/format.h>
#include <frozen/string.h>
#include <frozen/unordered_map.h>
#include <spdlog/spdlog.h>

namespace tsom
{
	SystemEditionState::SystemEditionState(Nz::ApplicationBase& app, ConfigFile& configFile, Nz::EnttWorld& world, Nz::Window& window, ClientBlockLibrary& blockLibrary, std::shared_ptr<const Nz::RenderTarget> renderTarget, ServerDatabase&& database) :
	m_renderTarget(std::move(renderTarget)),
	m_actionIndex(0),
	m_serverDatabase(std::move(database)),
	m_app(app),
	m_world(world),
	m_window(window),
	m_blockLibrary(blockLibrary),
	m_config(configFile),
	m_isMovingCamera(false),
	m_cameraSpeed(8.0f)
	{
		m_graphicsSettings.isBloomEnabled = m_config.GetBoolValue(Config::Graphics_EnableBloom);

		m_cameraRotation = Nz::EulerAnglesf::Zero();

		m_rootEntity = m_world.CreateEntity();
		m_rootEntity.emplace<EntityOwnerComponent>();

		ReloadChunkProcessorScripts();

		SetupEntityRegistry();

		SetupCamera();
		SetupSunlight();
		SetupSkybox();

		m_onKeyPressedSlot.Connect(m_window.GetEventHandler().OnKeyPressed, [this](const Nz::WindowEventHandler* /*eventHandler*/, const Nz::WindowEvent::KeyEvent& keyEvent)
		{
			if (keyEvent.alt || keyEvent.system || keyEvent.shift)
				return;

			ImGuiIO& io = ImGui::GetIO();
			if (io.WantCaptureKeyboard)
				return;

			if (keyEvent.control)
			{
				switch (keyEvent.virtualKey)
				{
					case Nz::Keyboard::VKey::S:
						Save();
						break;

					case Nz::Keyboard::VKey::Z:
						Undo();
						break;

					case Nz::Keyboard::VKey::Y:
						Redo();
						break;

					default:
						break;
				}
			}
		});

		m_onMouseButtonPressedSlot.Connect(m_window.GetEventHandler().OnMouseButtonPressed, [this](const Nz::WindowEventHandler* /*eventHandler*/, const Nz::WindowEvent::MouseButtonEvent& mouseButtonEvent)
		{
			ImGuiIO& io = ImGui::GetIO();
			if (io.WantCaptureMouse)
				return;

			if (mouseButtonEvent.button == Nz::Mouse::Right)
			{
				m_isMovingCamera = true;
				m_window.SetRelativeMouseMode(true);
			}
		});

		m_onMouseButtonReleasedSlot.Connect(m_window.GetEventHandler().OnMouseButtonReleased, [this](const Nz::WindowEventHandler* /*eventHandler*/, const Nz::WindowEvent::MouseButtonEvent& mouseButtonEvent)
		{
			ImGuiIO& io = ImGui::GetIO();
			if (io.WantCaptureMouse)
				return;

			if (mouseButtonEvent.button == Nz::Mouse::Right)
			{
				m_isMovingCamera = false;
				m_window.SetRelativeMouseMode(false);
			}
		});

		m_onMouseMovedSlot.Connect(m_window.GetEventHandler().OnMouseMoved, [this](const Nz::WindowEventHandler* /*eventHandler*/, const Nz::WindowEvent::MouseMoveEvent& moveEvent)
		{
			if (!m_isMovingCamera)
				return;

			float mouseSensitivity = m_config.GetFloatValue<float>(Config::Input_MouseSensitivity);

			m_cameraRotation.pitch -= moveEvent.deltaY * mouseSensitivity;
			m_cameraRotation.yaw -= moveEvent.deltaX * mouseSensitivity;
		});

		m_onMouseWheelMovedSlot.Connect(m_window.GetEventHandler().OnMouseWheelMoved, [this](const Nz::WindowEventHandler* /*eventHandler*/, const Nz::WindowEvent::MouseWheelEvent& wheelEvent)
		{
			if (!m_isMovingCamera)
				return;

			if (wheelEvent.delta > 0.f)
				m_cameraSpeed *= 2.0f * wheelEvent.delta;
			else
				m_cameraSpeed /= 2.0f * -wheelEvent.delta;

			m_cameraSpeed = std::clamp(m_cameraSpeed, 1.0f / 32.0f, 1.0f * 2048.0f);
		});

		LoadFromDatabase();
	}

	SystemEditionState::~SystemEditionState()
	{
		// This will destroy all entities we created
		m_rootEntity.destroy();

		// and chunk generation jobs should have been cancelled as well, wait for some completing jobs
		auto& taskScheduler = m_app.GetComponent<Nz::TaskSchedulerAppComponent>();
		taskScheduler.WaitForTasks();
	}

	void SystemEditionState::HandleMainMenu()
	{
		if (ImGui::BeginMenu("Edit"))
		{
			if (ImGui::MenuItem("Undo", "Ctrl+Z", nullptr, !m_actionStack.empty()))
				Undo();

			if (ImGui::MenuItem("Redo", "Ctrl+Y", nullptr, !m_redoStack.empty()))
				Redo();

			ImGui::EndMenu();
		}

		if (ImGui::BeginMenu("Options"))
		{
			if (ImGui::BeginMenu("Graphics"))
			{
				if (ImGui::MenuItem("Enable bloom", nullptr, &m_graphicsSettings.isBloomEnabled))
				{
					UpdateGraphicsSettings(true);
					spdlog::info("{} bloom", m_graphicsSettings.isBloomEnabled ? "Enabled" : "Disabled");
				}

				ImGui::EndMenu();
			}

			ImGui::EndMenu();
		}

		if (ImGui::BeginMenu("Scripts"))
		{
			if (ImGui::MenuItem("Reload"))
			{
				ReloadChunkProcessorScripts();
				spdlog::info("Reloaded scripts");
			}

			ImGui::EndMenu();
		}
	}

	void SystemEditionState::Redo()
	{
		if (m_redoStack.empty())
		{
			spdlog::info("Nothing to redo");
			return;
		}

		auto actionPtr = std::move(m_redoStack.back());
		m_redoStack.pop_back();

		actionPtr->Apply(*this);

		m_actionStack.push_back(std::move(actionPtr));

		spdlog::info("Redo: {}", m_actionStack.back()->GetName());
	}

	void SystemEditionState::Save()
	{
		bool succeeded = m_serverDatabase.Transaction([this](ServerDatabase& serverDatabase)
		{
			bool isEmpty = true;
			for (auto it = m_planets.begin(); it != m_planets.end();)
			{
				PlanetEntry& planetEntry = it.value();
				if (planetEntry.dataState != PlanetDataState::UpToDate)
				{
					switch (planetEntry.dataState)
					{
						case PlanetDataState::Created:
							planetEntry.planetData.id = serverDatabase.CreatePlanet(planetEntry.planetData);
							planetEntry.generatorDirty = true;

							for (auto& generator : planetEntry.planetGenerators)
								generator.generatorData.planetId = planetEntry.planetData.id;

							break;

						case PlanetDataState::Deleted:
							serverDatabase.DeletePlanet(planetEntry.planetData.id);
							break;

						case PlanetDataState::Updated:
							serverDatabase.UpdatePlanet(planetEntry.planetData.id, planetEntry.planetData);
							break;

						case PlanetDataState::UpToDate:
							NAZARA_UNREACHABLE();
					}

					isEmpty = false;
				}

				if (planetEntry.generatorDirty)
				{
					serverDatabase.DeleteAllPlanetGenerators(planetEntry.planetData.id);
					for (const auto& generator : planetEntry.planetGenerators)
						serverDatabase.CreatePlanetGenerator(generator.generatorData);

					isEmpty = false;
				}

				if (planetEntry.saveChunks)
				{
					auto& planet = planetEntry.entity.get<PlanetComponent>().planet;

					serverDatabase.DeleteAllPlanetChunks(planetEntry.planetData.id);

					Nz::ByteArray byteArray;
					std::vector<Nz::UInt8> compressedData;
					planet->ForEachChunk([&](const ChunkIndices& chunkIndices, const Chunk& chunk)
					{
						ChunkReadLock lock(&chunk);

						byteArray.Clear();

						Nz::ByteStream byteStream(&byteArray);
						chunk.Serialize(byteStream);

						Nz::UInt32 version = ChunkCompressor::Compress(std::span(byteArray.GetBuffer(), byteArray.GetSize()), compressedData);

						serverDatabase.StorePlanetChunk({
							.planetId = planetEntry.planetData.id,
							.position = chunkIndices,
							.version = version,
							.chunkData = std::span(compressedData.data(), compressedData.size()),
							.cacheState = false
						});
					});

					isEmpty = false;
				}

				++it;
			}

			return !isEmpty;
		});

		if (!succeeded)
		{
			spdlog::error("failed to save (is the database locked?)");
			return;
		}

		for (auto it = m_planets.begin(); it != m_planets.end(); ++it)
		{
			PlanetEntry& planetEntry = it.value();
			planetEntry.dataState = PlanetDataState::UpToDate;
			planetEntry.generatorDirty = false;
			planetEntry.saveChunks = false;
		}

		spdlog::info("Saved to database");
	}

	void SystemEditionState::Undo()
	{
		if (m_actionStack.empty())
		{
			spdlog::info("Nothing to undo");
			return;
		}

		auto actionPtr = std::move(m_actionStack.back());
		m_actionStack.pop_back();

		actionPtr->Revert(*this);

		m_redoStack.push_back(std::move(actionPtr));
		spdlog::info("Undo: {}", m_redoStack.back()->GetName());
	}

	void SystemEditionState::Update(Nz::Time elapsedTime)
	{
		if (m_isMovingCamera)
			UpdateCamera(elapsedTime);

		UpdateSunAndAtmospheres();

		if (ImGui::Begin("Planets"))
		{
			Nz::Uuid selectedPlanetUuid = m_selectedEntity.has_value() ? m_selectedEntity->selectedPlanetUuid : Nz::Uuid();

			bool isInContextMenu = false;
			auto& orderedPlanets = m_planets.values_container();
			for (std::size_t planetIndex = 0; planetIndex < orderedPlanets.size(); ++planetIndex)
			{
				Nz::Uuid planetUuid = orderedPlanets[planetIndex].first;
				const PlanetEntry& planetEntry = orderedPlanets[planetIndex].second;

				auto& planetNode = planetEntry.entity.get<Nz::NodeComponent>();
				auto& planet = planetEntry.entity.get<PlanetComponent>().planet;

				ImGuiTreeNodeFlags nodeFlags = ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_SpanFullWidth | ImGuiTreeNodeFlags_AllowOverlap | ImGuiTreeNodeFlags_Leaf;
				if (selectedPlanetUuid == planetUuid)
					nodeFlags |= ImGuiTreeNodeFlags_Selected;

				bool isOpen;
				if (!planetEntry.planetData.name.empty())
					isOpen = ImGui::TreeNodeEx(&planetEntry.planetData, nodeFlags, "%s", planetEntry.planetData.name.c_str());
				else
					isOpen = ImGui::TreeNodeEx(&planetEntry.planetData, nodeFlags, "Unnamed planet");

				if (isOpen)
				{
					if (ImGui::IsItemHovered())
					{
						if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
						{
							// Teleport to planet
							auto& planetNode = planetEntry.entity.get<Nz::NodeComponent>();
							auto& cameraNode = m_camera3D.get<Nz::NodeComponent>();

							cameraNode.SetPosition(planetNode.GetGlobalPosition() - cameraNode.GetGlobalRotation() * Nz::Vector3f::Forward() * 200.0f);
						}

						if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
						{
							if (selectedPlanetUuid != planetUuid)
							{
								auto& planetClassInstance = planetEntry.entity.get<ClassInstanceComponent>();

								m_selectedEntity.emplace(SelectedEntityData{
									.selectedPlanetUuid = planetUuid
								});
							}
						}
					}

					if (ImGui::BeginPopupContextItem(nullptr, ImGuiPopupFlags_MouseButtonRight))
					{
						isInContextMenu = true;

						if (ImGui::MenuItem("Remove planet"))
						{
							PushAction<RemovePlanetAction>(m_actionIndex++, planetUuid);
							continue;
						}

						ImGui::EndPopup();
					}

					ImGui::TreePop();
				}
			}

			if (!isInContextMenu && ImGui::BeginPopupContextWindow(nullptr, ImGuiPopupFlags_MouseButtonRight))
			{
				if (ImGui::MenuItem("Create planet"))
					PushAction<AddPlanetAction>(m_actionIndex++);

				ImGui::EndPopup();
			}
		}
		ImGui::End();

		if (m_selectedEntity)
		{
			SelectedEntityData& selectedEntityData = *m_selectedEntity;

			auto it = m_planets.find(selectedEntityData.selectedPlanetUuid);
			NazaraAssert(it != m_planets.end());

			PlanetEntry& planetEntry = it.value();
			auto& planetNode = planetEntry.entity.get<Nz::NodeComponent>();
			auto& planet = planetEntry.entity.get<PlanetComponent>().planet;
			auto& planetClassInstance = planetEntry.entity.get<ClassInstanceComponent>();

			if (ImGui::Begin("Planet data"))
			{
				std::array<char, 37> uuid = planetEntry.planetData.uniqueId.ToStringArray();
				ImGui::LabelText("UUID", "%s", uuid.data());

				InputText("Name", planetEntry.planetData.name, [&](const std::string& newName)
				{
					PushAction<UpdatePlanetNameAction>(m_actionIndex, selectedEntityData.selectedPlanetUuid, newName);
				});

				Nz::Vector3ui32 chunkCount = planetEntry.planetData.chunkCount;
				if (ImGui::DragScalarN("Chunk count", ImGuiDataType_U32, &chunkCount.x, 3))
				{
					PushAction<UpdatePlanetChunkCountAction>(m_actionIndex, selectedEntityData.selectedPlanetUuid, chunkCount);
				}

				Nz::Vector3d position = planetEntry.planetData.position;
				Nz::Vector3d originalPosition = position;
				if (ImGui::DragScalarN("Position", ImGuiDataType_Double, &position.x, 3))
				{
					PushAction<MovePlanetAction>(m_actionIndex, selectedEntityData.selectedPlanetUuid, position - originalPosition);
				}

				if (ImGui::IsItemDeactivatedAfterEdit())
					m_actionIndex++;

				ImGui::SeparatorText("Properties");

				auto planetClass = planetClassInstance.GetClass(); //< Not a const ref because updating properties will recreate it
				auto& planetClassProperties = planetClass->GetProperties();

				using CustomCallback = std::pair<std::optional<EntityProperty>, bool>(*)(entt::handle entity, const EntityProperty& properties);

				struct Custom
				{
					CustomCallback callback;
				};

				struct DragFloat
				{
					float min = -Nz::Infinity<float>();
					float max = Nz::Infinity<float>();
					float step = 1.0f;
				};

				struct EnumStringEntry
				{
					std::string_view label;
					std::string_view value;
				};

				struct EnumString
				{
					std::span<const EnumStringEntry> entries;
				};

				struct PropertyMetadata
				{
					std::string_view category;
					std::string_view label;
					std::variant<Custom, DragFloat, EnumString> constraint;
				};

				static constexpr std::array<EnumStringEntry, 4> s_shapeEnumString = {
					{
						{ "Round cube", "RoundCube" },
						{ "Split sphere", "SplitSphere" },
						{ "Sphere", "Sphere" },
						{ "Torus", "Torus" },
					}
				};

				static constexpr auto s_propertyMetadata = frozen::make_unordered_map<frozen::string, PropertyMetadata>({
					{"Atmosphere.DensityFalloff", { .category = "Atmosphere", .label = "Density Falloff", .constraint = DragFloat{.min = 0.0f, .max = Nz::Infinity(), .step = 0.1f}}},
					{"Atmosphere.MaxHeight", { .category = "Atmosphere", .label = "Max height", .constraint = DragFloat{ .min = 0.0f, .max = 1000.0f }}},
					{"Atmosphere.MieHeight", { .category = "Atmosphere", .label = "Mie Height", .constraint = DragFloat{ .min = 0.0f, .max = Nz::Infinity(), .step = 0.1f }}},
					{"Atmosphere.ScatteringStrength", { .category = "Atmosphere", .label = "Scattering strength", .constraint = DragFloat{ .min = 0.0f, .max = 10.0f, .step = 0.001f } } },
					{"Atmosphere.Shape", { .category = "Atmosphere", .label = "Shape", .constraint = EnumString{ s_shapeEnumString } } },
					{"Atmosphere.ShapeSettings",{ .category = "Atmosphere", .label = "Shape settings", .constraint = Custom{
						[](entt::handle entity, const EntityProperty& property) -> std::pair<std::optional<EntityProperty>, bool>
						{
							auto& planetClassInstance = entity.get<ClassInstanceComponent>();
							Nz::UInt32 shapeIndex = planetClassInstance.FindPropertyIndex("Atmosphere.Shape");
							NazaraAssert(shapeIndex != planetClassInstance.InvalidIndex);
							Nz::UInt32 shapeSettingsIndex = planetClassInstance.FindPropertyIndex("Atmosphere.ShapeSettings");
							NazaraAssert(shapeSettingsIndex != planetClassInstance.InvalidIndex);

							const std::string& atmosphereShape = planetClassInstance.GetProperty<EntityPropertyType::String>(shapeIndex);
							Nz::Vector4f shapeSettings = std::get<EntityPropertySingleValue<EntityPropertyType::Float4>>(property);

							// TODO: Switch to an atmosphere shape table
							bool changed = false;
							bool editionFinished = false;

							if (atmosphereShape == "RoundCube")
							{
								changed |= ImGui::DragFloat3("Planet size", &shapeSettings.x, 1.0f, 0.0f, 1000.f);
								if (ImGui::IsItemDeactivatedAfterEdit())
									editionFinished = true;

								changed |= ImGui::DragFloat("Planet corner radius", &shapeSettings.w, 1.0f, 0.0f, 128.f);
								if (ImGui::IsItemDeactivatedAfterEdit())
									editionFinished = true;

							}
							else if (atmosphereShape == "SplitSphere")
							{
								changed |= ImGui::DragFloat3("Secondary wavelengths", &shapeSettings.x, 0.1f, 0.0f, Nz::MaxValue());
								if (ImGui::IsItemDeactivatedAfterEdit())
									editionFinished = true;

								changed |= ImGui::DragFloat("Atmosphere radius", &shapeSettings.w, 1.0f, 0.0f, Nz::MaxValue());
								if (ImGui::IsItemDeactivatedAfterEdit())
									editionFinished = true;
							}
							else if (atmosphereShape == "Sphere")
							{
								changed |= ImGui::DragFloat("Atmosphere radius", &shapeSettings.x, 1.0f, 0.0f, Nz::MaxValue());
								if (ImGui::IsItemDeactivatedAfterEdit())
									editionFinished = true;
							}
							else if (atmosphereShape == "Torus")
							{
								changed |= ImGui::DragFloat("Torus radius", &shapeSettings.x, 1.0f, 0.0f, Nz::MaxValue());
								if (ImGui::IsItemDeactivatedAfterEdit())
									editionFinished = true;

								changed |= ImGui::DragFloat("Torus thickness", &shapeSettings.y, 1.0f, 0.0f, Nz::MaxValue());
								if (ImGui::IsItemDeactivatedAfterEdit())
									editionFinished = true;
							}

							return { changed ? std::optional<EntityProperty>(EntityPropertySingleValue<EntityPropertyType::Float4>(shapeSettings)) : std::nullopt, editionFinished};
						}
					}}},
					{"Atmosphere.WaveLengths", { .category = "Atmosphere", .label = "Wavelengths", .constraint = DragFloat{ .min = 0.0f, .max = Nz::Infinity(), .step = 0.1f } } },
				});

				const auto& planetProperties = planetClassInstance.GetProperties();
				for (std::size_t propertyIndex = 0; propertyIndex < planetClassProperties.size(); ++propertyIndex)
				{
					const auto& property = planetClassProperties[propertyIndex];

					auto metadataIt = s_propertyMetadata.find(frozen::string(property.name));
					const PropertyMetadata* metadata = metadataIt != s_propertyMetadata.end() ? &metadataIt->second : nullptr;

					std::string_view label = metadata ? metadata->label : property.name;

					if (const Custom* customField = metadata ? std::get_if<Custom>(&metadata->constraint) : nullptr)
					{
						const auto& [newValue, editionFinished] = customField->callback(planetEntry.entity, planetProperties[propertyIndex]);
						if (newValue)
						{
							PushAction<UpdatePlanetPropertyAction>(m_actionIndex, planetEntry.planetData.uniqueId, property.name, *newValue);
							if (editionFinished)
								m_actionIndex++;
						}
					}
					else
					{
						switch (property.type)
						{
							case EntityPropertyType::Bool:
							{
								bool value = std::get<EntityPropertySingleValue<EntityPropertyType::Bool>>(planetProperties[propertyIndex]);
								if (ImGui::Checkbox(label.data(), &value))
									PushAction<UpdatePlanetPropertyAction>(m_actionIndex++, planetEntry.planetData.uniqueId, property.name, EntityPropertySingleValue<EntityPropertyType::Bool>(value));

								break;
							}

							case EntityPropertyType::Float:
							{
								float value = std::get<EntityPropertySingleValue<EntityPropertyType::Float>>(planetProperties[propertyIndex]);

								if (const DragFloat* dragFloat = metadata ? std::get_if<DragFloat>(&metadata->constraint) : nullptr)
								{
									if (ImGui::DragFloat(label.data(), &value, dragFloat->step, dragFloat->min, dragFloat->max))
										PushAction<UpdatePlanetPropertyAction>(m_actionIndex, planetEntry.planetData.uniqueId, property.name, EntityPropertySingleValue<EntityPropertyType::Float>(value));
								}
								else
								{
									if (ImGui::InputFloat(label.data(), &value))
										PushAction<UpdatePlanetPropertyAction>(m_actionIndex, planetEntry.planetData.uniqueId, property.name, EntityPropertySingleValue<EntityPropertyType::Float>(value));
								}

								if (ImGui::IsItemDeactivatedAfterEdit())
									m_actionIndex++;

								break;
							}

							case EntityPropertyType::Float2:
							{
								Nz::Vector2f value = std::get<EntityPropertySingleValue<EntityPropertyType::Float2>>(planetProperties[propertyIndex]);

								if (const DragFloat* dragFloat = metadata ? std::get_if<DragFloat>(&metadata->constraint) : nullptr)
								{
									if (ImGui::DragFloat2(label.data(), &value.x, dragFloat->step, dragFloat->min, dragFloat->max))
										PushAction<UpdatePlanetPropertyAction>(m_actionIndex, planetEntry.planetData.uniqueId, property.name, EntityPropertySingleValue<EntityPropertyType::Float2>(value));
								}
								else
								{
									if (ImGui::InputFloat2(label.data(), &value.x))
										PushAction<UpdatePlanetPropertyAction>(m_actionIndex, planetEntry.planetData.uniqueId, property.name, EntityPropertySingleValue<EntityPropertyType::Float2>(value));
								}

								if (ImGui::IsItemDeactivatedAfterEdit())
									m_actionIndex++;

								break;
							}

							case EntityPropertyType::Float3:
							{
								Nz::Vector3f value = std::get<EntityPropertySingleValue<EntityPropertyType::Float3>>(planetProperties[propertyIndex]);

								if (const DragFloat* dragFloat = metadata ? std::get_if<DragFloat>(&metadata->constraint) : nullptr)
								{
									if (ImGui::DragFloat3(label.data(), &value.x, dragFloat->step, dragFloat->min, dragFloat->max))
										PushAction<UpdatePlanetPropertyAction>(m_actionIndex, planetEntry.planetData.uniqueId, property.name, EntityPropertySingleValue<EntityPropertyType::Float3>(value));
								}
								else
								{
									if (ImGui::InputFloat3(label.data(), &value.x))
										PushAction<UpdatePlanetPropertyAction>(m_actionIndex, planetEntry.planetData.uniqueId, property.name, EntityPropertySingleValue<EntityPropertyType::Float3>(value));
								}

								if (ImGui::IsItemDeactivatedAfterEdit())
									m_actionIndex++;

								break;
							}

							case EntityPropertyType::Integer:
							{
								Nz::Int64 value = std::get<EntityPropertySingleValue<EntityPropertyType::Integer>>(planetProperties[propertyIndex]);
								if (ImGui::InputScalar(label.data(), ImGuiDataType_S64, &value))
									PushAction<UpdatePlanetPropertyAction>(m_actionIndex, planetEntry.planetData.uniqueId, property.name, EntityPropertySingleValue<EntityPropertyType::Integer>(value));

								if (ImGui::IsItemDeactivatedAfterEdit())
									m_actionIndex++;

								break;
							}

							case EntityPropertyType::String:
							{
								const std::string& value = std::get<EntityPropertySingleValue<EntityPropertyType::String>>(planetProperties[propertyIndex]);

								if (const EnumString* enumString = metadata ? std::get_if<EnumString>(&metadata->constraint) : nullptr)
								{
									if (ImGui::BeginCombo(label.data(), value.c_str()))
									{
										for (const EnumStringEntry& entry : enumString->entries)
										{
											bool isSelected = (value == entry.value);

											if (ImGui::Selectable(entry.label.data(), &isSelected))
												PushAction<UpdatePlanetPropertyAction>(m_actionIndex++, planetEntry.planetData.uniqueId, property.name, EntityPropertySingleValue<EntityPropertyType::String>(std::string(entry.value)));

											if (isSelected)
												ImGui::SetItemDefaultFocus();
										}

										ImGui::EndCombo();
									}
								}
								else
								{
									const std::string& currentValue = planetClassInstance.GetProperty<EntityPropertyType::String>(propertyIndex);
									InputText(label.data(), currentValue, [&](const std::string& newValue)
									{
										PushAction<UpdatePlanetPropertyAction>(m_actionIndex++, planetEntry.planetData.uniqueId, property.name, EntityPropertySingleValue<EntityPropertyType::String>(newValue));
									});
								}

								break;
							}

							default:
								break;
						}
					}
				}

				ImGui::SeparatorText("Generation");

				for (std::size_t generatorIndex = 0; generatorIndex < planetEntry.planetGenerators.size(); ++generatorIndex)
				{
					ImGui::PushID(int(generatorIndex));
					NAZARA_DEFER({ ImGui::PopID(); });

					auto& generatorEntry = planetEntry.planetGenerators[generatorIndex];
					auto& generatorData = generatorEntry.generatorData;

					const std::string& label = !generatorData.label.empty() ? generatorData.label : generatorData.scriptName;
					if (ImGui::CollapsingHeader(label.c_str()))
					{
						if (generatorIndex > 0)
						{
							if (ImGui::Button("Move up"))
							{
								PushAction<SwapGeneratorAction>(m_actionIndex++, planetEntry.planetData.uniqueId, generatorIndex, generatorIndex - 1);
								break; //< Not ideal
							}

							ImGui::SameLine();
						}

						if (generatorIndex < planetEntry.planetGenerators.size() - 1)
						{
							if (ImGui::Button("Move down"))
							{
								PushAction<SwapGeneratorAction>(m_actionIndex++, planetEntry.planetData.uniqueId, generatorIndex, generatorIndex + 1);
								break; //< Not ideal
							}

							ImGui::SameLine();
						}

						if (ImGui::Button("Delete"))
						{
							PushAction<RemoveGeneratorAction>(m_actionIndex++, planetEntry.planetData.uniqueId, generatorIndex);
							generatorIndex--;
							continue;
						}

						InputText("Label", generatorData.label, [&](const std::string& newValue)
						{
							PushAction<UpdateGeneratorLabelAction>(m_actionIndex++, planetEntry.planetData.uniqueId, generatorIndex, newValue);
						});

						auto& chunkProcessorLibrary = m_app.GetComponent<ChunkProcessorLibraryAppComponent>();

						if (ImGui::BeginCombo("Script", generatorData.scriptName.c_str()))
						{
							chunkProcessorLibrary.ForEach([&](const std::string& generatorName, const ChunkProcessor& /*generator*/)
							{
								bool isSelected = (generatorName == generatorData.scriptName);

								if (ImGui::Selectable(generatorName.data(), &isSelected))
									PushAction<UpdateGeneratorScriptAction>(m_actionIndex++, planetEntry.planetData.uniqueId, generatorIndex, generatorName);

								if (isSelected)
									ImGui::SetItemDefaultFocus();

							});

							ImGui::EndCombo();
						}

						const ChunkProcessor* chunkProcessor = chunkProcessorLibrary.Get(generatorData.scriptName);
						if (!chunkProcessor)
						{
							ImGui::TextColored(ImColor(1.0f, 0.0f, 0.0), "invalid generator %s", generatorData.scriptName.c_str());
							continue;
						}

						if (generatorEntry.reloadProperties)
						{
							generatorEntry.propertyValues = ChunkProcessor::PropertiesFromJson(chunkProcessor->GetProperties(), generatorEntry.generatorData.properties);
							generatorEntry.reloadProperties = false;
						}

						for (const auto& property : chunkProcessor->GetProperties())
						{
							std::visit(Nz::Overloaded
							{
								[&](const ChunkProcessor::BlockTypeProperty& /*blockTypeProperty*/)
								{
									const std::string& blockName = std::get<EntityPropertySingleValue<EntityPropertyType::String>>(generatorEntry.propertyValues[property.name]);
									InputText(property.name.c_str(), blockName, [&](const std::string& newValue)
									{
										BlockIndex newBlockIndex = m_blockLibrary.GetBlockIndex(newValue);
										if (newBlockIndex != InvalidBlockIndex)
											PushAction<UpdateGeneratorPropertyAction>(m_actionIndex++, planetEntry.planetData.uniqueId, generatorIndex, property.name, EntityPropertySingleValue<EntityPropertyType::String>(newValue));
										else
											spdlog::error("invalid block \"{}\"", newValue);
									});
								},
								[&](const ChunkProcessor::BooleanProperty& /*booleanProperty*/)
								{
									bool value = std::get<EntityPropertySingleValue<EntityPropertyType::Bool>>(generatorEntry.propertyValues[property.name]);
									if (ImGui::Checkbox(property.name.c_str(), &value))
										PushAction<UpdateGeneratorPropertyAction>(m_actionIndex++, planetEntry.planetData.uniqueId, generatorIndex, property.name, EntityPropertySingleValue<EntityPropertyType::Bool>(value));
								},
								[&](const ChunkProcessor::FloatProperty& /*floatProperty*/)
								{
									float value = std::get<EntityPropertySingleValue<EntityPropertyType::Float>>(generatorEntry.propertyValues[property.name]);
									if (ImGui::InputFloat(property.name.c_str(), &value))
										PushAction<UpdateGeneratorPropertyAction>(m_actionIndex, planetEntry.planetData.uniqueId, generatorIndex, property.name, EntityPropertySingleValue<EntityPropertyType::Float>(value));

									if (ImGui::IsItemDeactivatedAfterEdit())
										m_actionIndex++;
								},
								[&](const ChunkProcessor::Float2Property& /*float2Property*/)
								{
									Nz::Vector2f value = std::get<EntityPropertySingleValue<EntityPropertyType::Float2>>(generatorEntry.propertyValues[property.name]);
									if (ImGui::InputFloat2(property.name.c_str(), &value.x))
										PushAction<UpdateGeneratorPropertyAction>(m_actionIndex, planetEntry.planetData.uniqueId, generatorIndex, property.name, EntityPropertySingleValue<EntityPropertyType::Float2>(value));

									if (ImGui::IsItemDeactivatedAfterEdit())
										m_actionIndex++;
								},
								[&](const ChunkProcessor::Float3Property& /*float3Property*/)
								{
									Nz::Vector3f value = std::get<EntityPropertySingleValue<EntityPropertyType::Float3>>(generatorEntry.propertyValues[property.name]);
									if (ImGui::InputFloat3(property.name.c_str(), &value.x))
										PushAction<UpdateGeneratorPropertyAction>(m_actionIndex, planetEntry.planetData.uniqueId, generatorIndex, property.name, EntityPropertySingleValue<EntityPropertyType::Float3>(value));

									if (ImGui::IsItemDeactivatedAfterEdit())
										m_actionIndex++;
								},
								[&](const ChunkProcessor::IntegerProperty& /*integerProperty*/)
								{
									Nz::Int64 value = std::get<EntityPropertySingleValue<EntityPropertyType::Integer>>(generatorEntry.propertyValues[property.name]);
									if (ImGui::InputScalar(property.name.c_str(), ImGuiDataType_S64, &value))
										PushAction<UpdateGeneratorPropertyAction>(m_actionIndex, planetEntry.planetData.uniqueId, generatorIndex, property.name, EntityPropertySingleValue<EntityPropertyType::Integer>(value));

									if (ImGui::IsItemDeactivatedAfterEdit())
										m_actionIndex++;
								}
							}, property.propertyData);
						}
					}
				}

				ImGui::Separator();

				if (ImGui::Button("Add generator"))
					PushAction<AddGeneratorAction>(m_actionIndex++, planetEntry.planetData.uniqueId);

				ImGui::BeginDisabled(planetEntry.generatorMonitor && !planetEntry.generatorMonitor->IsFinished());

				if (ImGui::Button("Generate"))
					GeneratePlanet(*planet, planetEntry, true);

				ImGui::EndDisabled();

				if (planetEntry.generatorMonitor && !planetEntry.generatorMonitor->IsFinished())
				{
					ImGui::SameLine();

					ImGui::PushStyleColor(ImGuiCol_Button, ImColor::HSV(0.0f, 0.6f, 0.6f).Value);
					ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImColor::HSV(0.0f, 0.7f, 0.7f).Value);
					ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImColor::HSV(0.0f, 0.8f, 0.8f).Value);
					ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));

					if (ImGui::Button("Stop"))
					{
						planetEntry.generatorMonitor->Cancel();
						planetEntry.generatorMonitor = nullptr;
					}

					ImGui::PopStyleColor(4);
				}

				if (ImGui::Button("Reload chunks from database"))
				{
					std::vector<Nz::UInt8> decompressedData;
					m_serverDatabase.GetAllPlanetChunks(planetEntry.planetData.id, [&](Database::PlanetChunk&& planetChunk)
					{
						Chunk* chunk = planet->GetChunk(planetChunk.position);
						if (!chunk)
						{
							spdlog::warn("planet {} ({}) has chunk {};{};{} which is not in planet boundaries", planetEntry.planetData.uniqueId.ToString(), planetEntry.planetData.name, planetChunk.position.x, planetChunk.position.y, planetChunk.position.z);
							return true;
						}

						ChunkCompressor::Decompress(planetChunk.version, planetChunk.chunkData, decompressedData);

						Nz::ByteStream byteStream(decompressedData.data(), decompressedData.size());

						ChunkWriteLock lock(chunk);
						chunk->Deserialize(byteStream);

						return true;
					});
				}

				ImGui::Checkbox("Save chunks to database next time", &planetEntry.saveChunks);

				if (planetEntry.generatorMonitor)
				{
					ImGui::ProgressBar(planetEntry.generatorMonitor->GetGlobalProgress());
					ImGui::SameLine();
					ImGui::Text("Progress");
				}
			}
			ImGui::End();

			Nz::DebugDrawer* debugDrawer = m_camera3D.get<Nz::CameraComponent>().AccessDebugDrawer();
			Nz::Vector3f planetSize = Nz::Vector3f(planetEntry.planetData.chunkCount) * Nz::Vector3f(Planet::ChunkSize) * 0.5f;
			debugDrawer->DrawBox(Nz::Boxf(planetNode.GetGlobalPosition() - planetSize * 0.5f, planetSize), Nz::Color::Green());
		}
	}

	void SystemEditionState::AddPlanet(FullPlanetDatabase&& fullPlanetData)
	{
		const auto& planetClass = m_entityRegistry.FindClass(fullPlanetData.planetData.type);
		if (!planetClass)
		{
			spdlog::error("unknown planet type {} for planet {}", fullPlanetData.planetData.type, fullPlanetData.planetData.uniqueId.ToString());
			return;
		}

		std::vector<EntityProperty> properties = planetClass->PropertiesFromJson(fullPlanetData.planetData.properties);

		entt::handle planetEntity = m_world.CreateEntity();
		m_rootEntity.get<EntityOwnerComponent>().Register(planetEntity);

		auto& planetEntry = m_planets[fullPlanetData.planetData.uniqueId];
		planetEntry.entity = planetEntity;
		static_cast<Database::PlanetPartial&>(planetEntry.planetData) = std::move(fullPlanetData.planetData);

		planetEntity.emplace<EntityOwnerComponent>();
		planetEntity.emplace<Nz::NodeComponent>(Nz::Vector3f(planetEntry.planetData.position));
		auto& planetClassInstance = planetEntity.emplace<ClassInstanceComponent>(planetClass, std::move(properties));

		planetClass->InitAndActivateEntity(planetEntity);

		auto& planet = planetEntity.get<PlanetComponent>().planet;

		planet->AddChunks(planetEntry.planetData.chunkCount);
		{
			std::vector<Nz::UInt8> decompressedData;
			for (const auto& [chunkIndices, planetChunk] : fullPlanetData.planetChunks)
			{
				Chunk* chunk = planet->GetChunk(chunkIndices);
				if (!chunk)
				{
					spdlog::error("planet {} ({}) has chunk {};{};{} which is not in planet boundaries", planetEntry.planetData.uniqueId.ToString(), planetEntry.planetData.name, chunkIndices.x, chunkIndices.y, chunkIndices.z);
					continue;
				}

				ChunkCompressor::Decompress(planetChunk.chunkVersion, planetChunk.chunkData, decompressedData);

				Nz::ByteStream byteStream(decompressedData.data(), decompressedData.size());

				ChunkWriteLock lock(chunk);
				chunk->Deserialize(byteStream);
			};
		}

		for (auto& planetGeneratorData : fullPlanetData.planetGenerators)
		{
			auto& generatorEntry = planetEntry.planetGenerators.emplace_back();
			generatorEntry.generatorData = std::move(planetGeneratorData);
		};

		if (!planetEntry.planetGenerators.empty())
			GeneratePlanet(*planet, planetEntry, false);
	}

	std::size_t SystemEditionState::AddPlanetGenerator(Nz::Uuid planetUuid, Database::PlanetGenerator&& generatorData)
	{
		auto it = m_planets.find(planetUuid);
		NazaraAssert(it != m_planets.end());

		auto& planetEntry = it.value();
		planetEntry.generatorDirty = true;

		std::size_t generatorIndex = planetEntry.planetGenerators.size();
		auto& generatorEntry = planetEntry.planetGenerators.emplace_back();
		generatorEntry.generatorData = std::move(generatorData);

		return generatorIndex;
	}

	void SystemEditionState::AddPlanetGenerator(Nz::Uuid planetUuid, std::size_t generatorIndex, Database::PlanetGenerator&& generatorData)
	{
		auto it = m_planets.find(planetUuid);
		NazaraAssert(it != m_planets.end());

		auto& planetEntry = it.value();
		planetEntry.generatorDirty = true;

		auto& generatorEntry = *planetEntry.planetGenerators.emplace(planetEntry.planetGenerators.begin() + generatorIndex);
		generatorEntry.generatorData = std::move(generatorData);
	}

	void SystemEditionState::RemovePlanet(Nz::Uuid planetUuid)
	{
		auto it = m_planets.find(planetUuid);
		NazaraAssert(it != m_planets.end());
		auto& planetEntry = it.value();
		if (planetEntry.generatorMonitor)
			planetEntry.generatorMonitor->Cancel();

		planetEntry.entity.destroy();

		if (m_selectedEntity && m_selectedEntity->selectedPlanetUuid == planetEntry.planetData.uniqueId)
			m_selectedEntity = {};

		m_planets.erase(it);
	}

	void SystemEditionState::RemovePlanet(Nz::Uuid planetUuid, Nz::FunctionRef<void(FullPlanetDatabase&& planetGeneratorEntry)> callback)
	{
		auto it = m_planets.find(planetUuid);
		NazaraAssert(it != m_planets.end());
		auto& planetEntry = it.value();

		// Save all planet data (including generator, chunks)
		FullPlanetDatabase fullPlanetData;
		fullPlanetData.planetData = std::move(planetEntry.planetData);

		// Save generators
		fullPlanetData.planetGenerators.reserve(planetEntry.planetGenerators.size());
		for (auto& generatorEntry : planetEntry.planetGenerators)
			fullPlanetData.planetGenerators.push_back(std::move(generatorEntry.generatorData));

		// Save chunks
		auto& planet = planetEntry.entity.get<PlanetComponent>().planet;

		Nz::ByteArray byteArray;
		std::vector<Nz::UInt8> compressedData;
		planet->ForEachChunk([&](const ChunkIndices& chunkIndices, const Chunk& chunk)
		{
			ChunkReadLock lock(&chunk);

			byteArray.Clear();

			Nz::ByteStream byteStream(&byteArray);
			chunk.Serialize(byteStream);

			Nz::UInt32 version = ChunkCompressor::Compress(std::span(byteArray.GetBuffer(), byteArray.GetSize()), compressedData);

			auto& chunkEntry = fullPlanetData.planetChunks[chunkIndices];
			chunkEntry.chunkVersion = version;
			chunkEntry.chunkData = std::move(compressedData);
		});

		callback(std::move(fullPlanetData));

		RemovePlanet(planetUuid);
	}

	void SystemEditionState::RemovePlanetGenerator(Nz::Uuid planetUuid, std::size_t generatorIndex, Nz::FunctionRef<void(Database::PlanetGenerator&& planetGeneratorEntry)> callback)
	{
		auto it = m_planets.find(planetUuid);
		NazaraAssert(it != m_planets.end());

		auto& planetEntry = it.value();
		planetEntry.generatorDirty = true;

		NazaraAssert(generatorIndex < planetEntry.planetGenerators.size());

		if (callback)
			callback(std::move(planetEntry.planetGenerators[generatorIndex].generatorData));

		planetEntry.planetGenerators.erase(planetEntry.planetGenerators.begin() + generatorIndex);
	}

	void SystemEditionState::SwapPlanetGenerators(Nz::Uuid planetUuid, std::size_t generatorIndex1, std::size_t generatorIndex2)
	{
		auto it = m_planets.find(planetUuid);
		NazaraAssert(it != m_planets.end());

		auto& planetEntry = it.value();
		planetEntry.generatorDirty = true;

		NazaraAssert(generatorIndex1 < planetEntry.planetGenerators.size());
		NazaraAssert(generatorIndex2 < planetEntry.planetGenerators.size());
		std::swap(planetEntry.planetGenerators[generatorIndex1], planetEntry.planetGenerators[generatorIndex2]);
	}

	void SystemEditionState::UpdatePlanet(Nz::Uuid planetUuid, Nz::FunctionRef<PlanetInvalidation(Database::Planet& planetEntry)> callback)
	{
		auto it = m_planets.find(planetUuid);
		NazaraAssert(it != m_planets.end());

		auto& planetEntry = it.value();
		PlanetInvalidation invalidation = callback(planetEntry.planetData);

		if (planetEntry.dataState == PlanetDataState::UpToDate)
			planetEntry.dataState = PlanetDataState::Updated;

		switch (invalidation)
		{
			case PlanetInvalidation::ChunkCount:
			case PlanetInvalidation::Name:
				break;

			case PlanetInvalidation::Properties:
			{
				auto& classInstance = planetEntry.entity.get<ClassInstanceComponent>();
				const auto& planetClass = classInstance.GetClass();
				std::vector<EntityProperty> properties = planetClass->PropertiesFromJson(planetEntry.planetData.properties);
				classInstance.UpdateProperties(properties);
				break;
			}

			case PlanetInvalidation::Transform:
			{
				auto& node = planetEntry.entity.get<Nz::NodeComponent>();
				node.SetGlobalPosition(Nz::Vector3f(planetEntry.planetData.position));
				break;
			}
		}
	}

	void SystemEditionState::UpdatePlanetGenerator(Nz::Uuid planetUuid, std::size_t generatorIndex, Nz::FunctionRef<PlanetGeneratorInvalidation(Database::PlanetGenerator& planetGeneratorEntry)> callback)
	{
		auto it = m_planets.find(planetUuid);
		NazaraAssert(it != m_planets.end());

		auto& planetEntry = it.value();
		NazaraAssert(generatorIndex < planetEntry.planetGenerators.size());
		auto& generatorEntry = planetEntry.planetGenerators[generatorIndex];
		PlanetGeneratorInvalidation invalidation = callback(generatorEntry.generatorData);
		planetEntry.generatorDirty = true;

		switch (invalidation)
		{
			case PlanetGeneratorInvalidation::Label:
				break;

			case PlanetGeneratorInvalidation::Properties:
			case PlanetGeneratorInvalidation::Script:
			{
				generatorEntry.reloadProperties = true;
				break;
			}
		}
	}

	void SystemEditionState::GeneratePlanet(ChunkContainer& chunkContainer, PlanetEntry& planetEntry, bool overwriteContent)
	{
		auto& chunkProcessorLibrary = m_app.GetComponent<ChunkProcessorLibraryAppComponent>();

		auto generator = std::make_shared<ChunkGenerator>();
		for (auto& generatorEntry : planetEntry.planetGenerators)
		{
			const ChunkProcessor* chunkProcessor = chunkProcessorLibrary.Get(generatorEntry.generatorData.scriptName);
			if (chunkProcessor)
			{
				if (generatorEntry.reloadProperties)
				{
					generatorEntry.propertyValues = ChunkProcessor::PropertiesFromJson(chunkProcessor->GetProperties(), generatorEntry.generatorData.properties);
					generatorEntry.reloadProperties = false;
				}

				generator->AddPass(chunkProcessor->shared_from_this(), generatorEntry.propertyValues);
			}
		}

		if (overwriteContent)
		{
			chunkContainer.ClearChunks();
			chunkContainer.AddChunks(planetEntry.planetData.chunkCount);
		}

		auto& taskScheduler = m_app.GetComponent<Nz::TaskSchedulerAppComponent>();
		planetEntry.generatorMonitor = generator->GenerateAsync(taskScheduler, chunkContainer, overwriteContent);
	}

	void SystemEditionState::InputText(const char* label, const std::string& value, Nz::FunctionRef<void(const std::string&)> finishedCallback)
	{
		ImGuiInputTextFlags flags = ImGuiInputTextFlags_CallbackResize | ImGuiInputTextFlags_CallbackCharFilter;

		auto callback = [](ImGuiInputTextCallbackData* data) -> int
		{
			TextShadowCopy* textShadowCopy = static_cast<TextShadowCopy*>(data->UserData);

			if (data->EventFlag == ImGuiInputTextFlags_CallbackResize)
			{
				textShadowCopy->stringBuffer.resize(data->BufTextLen);
				data->Buf = textShadowCopy->stringBuffer.data();
			}
			else if (data->EventFlag == ImGuiInputTextFlags_CallbackCharFilter)
			{
				// Ensure the original string is not modified
				if (textShadowCopy->activatedId != data->ID)
					return 1;
			}

			return 0;
		};

		ImGuiID inputId = ImGui::GetID(label);

		bool isUsingShadowBuffer = m_textShadowCopy.activatedId == inputId;

		char* textBuffer = isUsingShadowBuffer ? m_textShadowCopy.stringBuffer.data() : const_cast<char*>(value.data());
		std::size_t capacity = isUsingShadowBuffer ? m_textShadowCopy.stringBuffer.capacity() + 1 : value.capacity() + 1;

		ImGui::InputText(label, textBuffer, capacity, flags, callback, &m_textShadowCopy);

		if (ImGui::IsItemActivated())
		{
			m_textShadowCopy.activatedId = inputId;
			m_textShadowCopy.stringBuffer = value;
		}
		else if (ImGui::IsItemDeactivated() && m_textShadowCopy.activatedId == inputId)
		{
			m_textShadowCopy.activatedId = 0;
			if (m_textShadowCopy.stringBuffer != value)
				finishedCallback(m_textShadowCopy.stringBuffer);
		}
	}

	void SystemEditionState::LoadFromDatabase()
	{
		auto& taskScheduler = m_app.GetComponent<Nz::TaskSchedulerAppComponent>();
		m_serverDatabase.GetAllPlanets([&](Database::Planet&& planetData)
		{
			const auto& planetClass = m_entityRegistry.FindClass(planetData.type);
			if (!planetClass)
			{
				spdlog::error("unknown planet type {} for planet {}", planetData.type, planetData.id);
				return true;
			}

			std::vector<EntityProperty> properties = planetClass->PropertiesFromJson(planetData.properties);

			entt::handle planetEntity = m_world.CreateEntity();
			m_rootEntity.get<EntityOwnerComponent>().Register(planetEntity);

			if (planetData.uniqueId.IsNull())
				planetData.uniqueId = Nz::Uuid::Generate();

			auto& planetEntry = m_planets[planetData.uniqueId];
			planetEntry.entity = planetEntity;
			planetEntry.planetData = std::move(planetData);

			planetEntity.emplace<EntityOwnerComponent>();
			planetEntity.emplace<Nz::NodeComponent>(Nz::Vector3f(planetEntry.planetData.position));
			auto& planetClassInstance = planetEntity.emplace<ClassInstanceComponent>(planetClass, std::move(properties));

			planetClass->InitAndActivateEntity(planetEntity);

			auto& planet = planetEntity.get<PlanetComponent>().planet;

			planet->AddChunks(planetEntry.planetData.chunkCount);

			std::vector<Nz::UInt8> decompressedData;
			m_serverDatabase.GetAllPlanetChunks(planetEntry.planetData.id, [&](Database::PlanetChunk&& planetChunk)
			{
				Chunk* chunk = planet->GetChunk(planetChunk.position);
				if (!chunk)
				{
					spdlog::error("planet {} ({}) has chunk {};{};{} which is not in planet boundaries", planetEntry.planetData.uniqueId.ToString(), planetEntry.planetData.name, planetChunk.position.x, planetChunk.position.y, planetChunk.position.z);
					return true;
				}

				ChunkCompressor::Decompress(planetChunk.version, planetChunk.chunkData, decompressedData);

				Nz::ByteStream byteStream(decompressedData.data(), decompressedData.size());

				ChunkWriteLock lock(chunk);
				chunk->Deserialize(byteStream);

				return true;
			});

			m_serverDatabase.GetAllPlanetGenerators(planetEntry.planetData.id, [&](Database::PlanetGenerator&& planetGeneratorData)
			{
				auto& generatorEntry = planetEntry.planetGenerators.emplace_back();
				generatorEntry.generatorData = std::move(planetGeneratorData);

				return true;
			});

			GeneratePlanet(*planet, planetEntry, false);

			/*m_serverDatabase.GetAllPlanetEntities(planetEntry.planetData.id, [&](Database::PlanetEntity&& planetEntityData)
			{
				std::shared_ptr<const EntityClass> entityClass = m_entityRegistry.FindClass(planetEntityData.className);
				if (!entityClass)
				{
					spdlog::error("Database entity {} has unknown class {}", planetEntityData.uniqueId.ToString(), planetEntityData.className);
					return true;
				}

				entt::handle entity = m_world.CreateEntity();
				planetEntity.get<EntityOwnerComponent>().Register(entity);

				auto& entityNode = entity.emplace<Nz::NodeComponent>(planetEntityData.position, planetEntityData.rotation);
				entityNode.SetParent(planetEntity);

				entity.emplace<ClassInstanceComponent>(entityClass, entityClass->PropertiesFromJson(planetEntityData.properties));
				entityClass->InitAndActivateEntity(entity);

				return true;
			});*/

			return true;
		});
	}

	void SystemEditionState::ReloadChunkProcessorScripts()
	{
		auto& chunkProcessorLibrary = m_app.GetComponent<ChunkProcessorLibraryAppComponent>();
		chunkProcessorLibrary.Reload();

		for (auto it = m_planets.begin(); it != m_planets.end(); ++it)
		{
			auto& planetEntry = it.value();
			for (auto& generatorEntry : planetEntry.planetGenerators)
				generatorEntry.reloadProperties = true;
		}
	}

	void SystemEditionState::SetupCamera()
	{
		auto& filesystem = m_app.GetComponent<Nz::FilesystemAppComponent>();

		m_camera3D = m_world.CreateEntity();
		m_rootEntity.get<EntityOwnerComponent>().Register(m_camera3D);

		auto& cameraNode = m_camera3D.emplace<Nz::NodeComponent>();

		m_frameGraph = filesystem.Load<Nz::ScriptableFrameGraph>("CookedAssets/Passes/3d.lua");
		UpdateGraphicsSettings(false);

		auto& cameraComponent = m_camera3D.emplace<Nz::CameraComponent>(m_renderTarget, m_frameGraph->Build());
		cameraComponent.EnableInfiniteZFar(true);
		cameraComponent.EnableReversedZ(true);
		cameraComponent.UpdateClearColor(Nz::Color::Black());
		cameraComponent.UpdateClearDepth(0.f);
		cameraComponent.UpdateFOV(Constants::DefaultCameraFOV);
		cameraComponent.UpdateRenderMask(Constants::RenderMask3D);
		cameraComponent.UpdateZNear(0.1f);
		cameraComponent.UpdateZFar(5000.f); //< when infinite zfar is enabled, zfar is used as a limit for directional lights
	}

	void SystemEditionState::SetupEntityRegistry()
	{
		m_entityRegistry.RegisterClassLibrary<ClientChunkClassLibrary>(m_app, m_config, m_blockLibrary);
		m_entityRegistry.RegisterClassLibrary<ClientEntityClassLibrary>(m_app);
	}

	void SystemEditionState::SetupSunlight()
	{
		m_sunLightEntity = m_world.CreateEntity();
		m_rootEntity.get<EntityOwnerComponent>().Register(m_camera3D);

		m_sunLightEntity.emplace<Nz::NodeComponent>();

		auto& atmosphereScatteringCameraSettings = m_camera3D.get_or_emplace<AtmosphereScatteringCameraSettings>();
		atmosphereScatteringCameraSettings.sunDir = m_sunLightEntity.get<Nz::NodeComponent>().GetBackward();

		Nz::UInt32 shadowMapSize = m_config.GetIntegerValue<Nz::UInt32>(Config::Graphics_SunShadowMapSize);

		auto& lightComponent = m_sunLightEntity.emplace<Nz::LightComponent>();
		auto& dirLight = lightComponent.AddLight<Nz::DirectionalLight>(Constants::RenderMask3D);
		dirLight.UpdateAmbientFactor(0.05f);
		dirLight.EnableShadowCasting(true);
		dirLight.UpdateShadowMapSettings(shadowMapSize, Nz::PixelFormat::Depth16);
		dirLight.UpdateEnergy(5.f);
		dirLight.EnableFixedShadowCascadeSplit(true);

		m_onGraphicsSunShadowMapSizeUpdatedSlot.Connect(m_config.GetIntegerUpdateSignal(Config::Graphics_SunShadowMapSize), [this](long long shadowMapSize)
		{
			auto& lightComponent = m_sunLightEntity.get<Nz::LightComponent>();
			Nz::DirectionalLight& dirLight = Nz::SafeCast<Nz::DirectionalLight&>(*lightComponent.GetLightEntry(0).light);
			dirLight.UpdateShadowMapSize(Nz::SafeCaster(shadowMapSize));
		});

		float splitFactors[] = { 0.00075f, 0.003f, 0.03f };
		dirLight.UpdateShadowCascadeFixedSplitFactors(splitFactors);
	}

	void SystemEditionState::SetupSkybox()
	{
		auto& clientAssets = m_app.GetComponent<ClientAssetLibraryAppComponent>();

		m_skyboxEntity = m_world.CreateEntity();
		m_rootEntity.get<EntityOwnerComponent>().Register(m_skyboxEntity);

		m_skyboxEntity.emplace<Nz::GraphicsComponent>(clientAssets.GetModel("SkyboxCube"), Constants::RenderMask3D);

		// Setup entity position and attach it to the camera (position only, camera rotation does not impact skybox)
		auto& skyboxNode = m_skyboxEntity.emplace<Nz::NodeComponent>();
		skyboxNode.SetInheritRotation(false);
		skyboxNode.SetParent(m_camera3D);
	}

	void SystemEditionState::UpdateCamera(Nz::Time elapsedTime)
	{
		float cameraSpeed = m_cameraSpeed * elapsedTime.AsSeconds();
		float cameraRotationSpeed = 90.f * elapsedTime.AsSeconds();
		if (Nz::Keyboard::IsKeyPressed(Nz::Keyboard::VKey::LShift))
			cameraSpeed *= 10.f;

		auto& cameraNode = m_camera3D.get<Nz::NodeComponent>();
		Nz::Vector3f cameraPos = cameraNode.GetPosition();
		Nz::Quaternionf cameraRot = cameraNode.GetRotation();

		if (Nz::Keyboard::IsKeyPressed(Nz::Keyboard::Scancode::W))
			cameraPos += cameraNode.GetForward() * cameraSpeed;

		if (Nz::Keyboard::IsKeyPressed(Nz::Keyboard::Scancode::S))
			cameraPos += cameraNode.GetBackward() * cameraSpeed;

		if (Nz::Keyboard::IsKeyPressed(Nz::Keyboard::Scancode::A))
			cameraPos += cameraNode.GetLeft() * cameraSpeed;

		if (Nz::Keyboard::IsKeyPressed(Nz::Keyboard::Scancode::D))
			cameraPos += cameraNode.GetRight() * cameraSpeed;

		if (Nz::Keyboard::IsKeyPressed(Nz::Keyboard::Scancode::Q))
			m_cameraRotation.roll -= cameraRotationSpeed;

		if (Nz::Keyboard::IsKeyPressed(Nz::Keyboard::Scancode::E))
			m_cameraRotation.roll += cameraRotationSpeed;

		if (Nz::Keyboard::IsKeyPressed(Nz::Keyboard::Scancode::Space))
			cameraPos += cameraNode.GetUp() * cameraSpeed;

		if (Nz::Keyboard::IsKeyPressed(Nz::Keyboard::Scancode::LControl))
			cameraPos += cameraNode.GetDown() * cameraSpeed;

		cameraRot = Nz::Quaternionf::CombineRotations(cameraRot, Nz::Quaternionf(Nz::DegreeAnglef(m_cameraRotation.yaw), cameraNode.GetUp()));
		cameraRot = Nz::Quaternionf::CombineRotations(cameraRot, Nz::Quaternionf(Nz::DegreeAnglef(m_cameraRotation.pitch), cameraNode.GetRight()));
		cameraRot = Nz::Quaternionf::CombineRotations(cameraRot, Nz::Quaternionf(Nz::DegreeAnglef(m_cameraRotation.roll), cameraNode.GetForward()));
		cameraRot.Normalize();

		m_cameraRotation = Nz::EulerAnglesf::Zero();

		cameraNode.SetTransform(cameraPos, cameraRot);
	}

	void SystemEditionState::UpdateGraphicsSettings(bool applyPipeline)
	{
		m_frameGraph->SetConfig("Bloom", m_graphicsSettings.isBloomEnabled);

		if (applyPipeline)
		{
			auto& cameraComponent = m_camera3D.get<Nz::CameraComponent>();
			cameraComponent.UpdatePipelinePasses(m_frameGraph->Build());
		}
	}

	void SystemEditionState::UpdateSunAndAtmospheres()
	{
		auto& cameraNode = m_camera3D.get<Nz::NodeComponent>();

		// Handle sunlight based on our absolute-ish position
		constexpr Nz::Vector3f sunAbsolutePosition = Nz::Vector3f::Zero();
		constexpr double sunRadius = 500.0f;

		// Sun position
		Nz::Vector3f cameraToSun = cameraNode.GetPosition() - sunAbsolutePosition;
		float mieScattering = 1.0 / std::sqrt(1.0 + (4.0 * sunRadius * sunRadius) / cameraToSun.GetSquaredLength());

		float sunDistance;
		auto& sunLightNode = m_sunLightEntity.get<Nz::NodeComponent>();
		sunLightNode.SetRotation(Nz::Quaternionf::RotationBetween(Nz::Vector3f::Forward(), Nz::Vector3f(cameraToSun.GetNormal(&sunDistance))));

		auto& atmosphereScatteringCameraSettings = m_camera3D.get<AtmosphereScatteringCameraSettings>();
		atmosphereScatteringCameraSettings.sunDir = m_sunLightEntity.get<Nz::NodeComponent>().GetBackward();
		atmosphereScatteringCameraSettings.mieScattering = mieScattering;
		atmosphereScatteringCameraSettings.sunDistance = sunDistance;

		// Compute sun direction for all atmospheres
		entt::registry& registry = m_world.GetRegistry();
		auto view = registry.view<Nz::NodeComponent, AtmosphereScattering>(entt::exclude<Nz::DisabledComponent>);
		for (auto [entity, entityNode, atmosphereScattering] : view.each())
		{
			Nz::Vector3f atmosphereToSun = entityNode.GetGlobalPosition() - sunAbsolutePosition;
			float mieScattering = 1.0 / std::sqrt(1.0 + (4.0 * sunRadius * sunRadius) / atmosphereToSun.GetSquaredLength());

			atmosphereScattering.sunDir = -atmosphereToSun.GetNormal();
			atmosphereScattering.mieScattering = static_cast<float>(mieScattering);
		}
	}
}
