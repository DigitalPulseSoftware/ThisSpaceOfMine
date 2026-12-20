// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#include <Editor/EditorAppComponent.hpp>
#include <ClientLib/ClientConfigs.hpp>
#include <ClientLib/ClientFramePipeline.hpp>
#include <ClientLib/RenderConstants.hpp>
#include <ClientLib/Rendering/AtmosphereScatteringPipelinePass.hpp>
#include <ClientLib/Rendering/SSAOPipelinePass.hpp>
#include <ClientLib/Systems/AnimationSystem.hpp>
#include <ClientLib/Systems/LevelOfDetailSystem.hpp>
#include <ClientLib/Systems/NetworkMovementInterpolationSystem.hpp>
#include <ClientLib/Systems/PhysicsInterpolationSystem.hpp>
#include <ClientLib/Systems/TransformCopySystem.hpp>
#include <CommonLib/InternalConstants.hpp>
#include <CommonLib/Physics/PhysicsSettings.hpp>
#include <CommonLib/Systems/ChunkEntitiesSystem.hpp>
#include <CommonLib/Systems/TickSystem.hpp>
#include <Editor/EditorConfigAppComponent.hpp>
#include <Editor/EditorConfigs.hpp>
#include <Editor/ImGuiConsole.hpp>
#include <Editor/SystemEditionState.hpp>
#include <ServerLib/ChunkProcessorLibraryAppComponent.hpp>
#include <Nazara/Core/ApplicationBase.hpp>
#include <Nazara/Core/Clock.hpp>
#include <Nazara/Core/EntitySystemAppComponent.hpp>
#include <Nazara/Core/EnttWorld.hpp>
#include <Nazara/Core/FilesystemAppComponent.hpp>
#include <Nazara/Core/Components/NodeComponent.hpp>
#include <Nazara/Core/Systems/LifetimeSystem.hpp>
#include <Nazara/Graphics/Graphics.hpp>
#include <Nazara/Graphics/RenderWindow.hpp>
#include <Nazara/Graphics/Components/CameraComponent.hpp>
#include <Nazara/Graphics/Plugins/ScriptableFrameGraph.hpp>
#include <Nazara/Graphics/Systems/RenderSystem.hpp>
#include <Nazara/Physics3D/Systems/Physics3DSystem.hpp>
#include <Nazara/Platform/MessageBox.hpp>
#include <Nazara/Platform/WindowingAppComponent.hpp>
#include <NazaraUtils/EnumArray.hpp>
#include <imgui.h>
#include <spdlog/spdlog.h>
#include <algorithm>
#include <charconv>

namespace tsom
{
	namespace
	{
		enum class MandatoryFeature
		{
			BC1_sRGB,
			BC3_sRGB,
			BC4,
			BC5,
			Depth32F,
			PersistentMapping,
			StorageBuffers,

			Max = StorageBuffers
		};

		constexpr Nz::EnumArray<MandatoryFeature, std::string_view> s_featureNames = {
			"BC1_sRGB pixel format",
			"BC3_sRGB pixel format",
			"BC4 pixel format",
			"BC5 pixel format",
			"Depth32F depth-buffers",
			"persistent mapping",
			"storage buffers"
		};

		constexpr std::string_view s_imguiConfigFile = "imgui_editor.ini";
	}

	EditorAppComponent::EditorAppComponent(Nz::ApplicationBase& app) :
	ApplicationComponent(app),
	m_world(nullptr)
	{
		m_imguiConsole = std::make_shared<ImGuiConsole>();
		spdlog::default_logger()->sinks().push_back(m_imguiConsole);
	}

	EditorAppComponent::~EditorAppComponent() = default;

	void EditorAppComponent::Start()
	{
		// Check if GPU has minimum required specs
		const Nz::GpuDevice& gpuDevice = *Nz::Graphics::Instance()->GetGpuDevice();
		const Nz::GpuDeviceFeatures& renderDeviceFeatures = gpuDevice.GetEnabledFeatures();

		Nz::EnumArray<MandatoryFeature, bool> featureTests = {
			gpuDevice.IsTextureFormatSupported(Nz::PixelFormat::BC1_RGBA_Unorm, Nz::TextureUsage::ShaderSampling),
			gpuDevice.IsTextureFormatSupported(Nz::PixelFormat::BC3_Unorm, Nz::TextureUsage::ShaderSampling),
			gpuDevice.IsTextureFormatSupported(Nz::PixelFormat::BC4_Unorm, Nz::TextureUsage::ShaderSampling),
			gpuDevice.IsTextureFormatSupported(Nz::PixelFormat::BC5_Unorm, Nz::TextureUsage::ShaderSampling),
			gpuDevice.IsTextureFormatSupported(Nz::PixelFormat::Depth32F, Nz::TextureUsage::DepthStencilAttachment),
			renderDeviceFeatures.persistentMapping,
			renderDeviceFeatures.storageBuffers
		};

		// Test if all mandatory features are supported
		if (std::find(featureTests.begin(), featureTests.end(), false) != featureTests.end())
		{
			std::string missingFeatures;
			for (auto&& [feature, supported] : featureTests.iter_kv())
			{
				if (!supported)
				{
					if (!missingFeatures.empty())
						missingFeatures += ", ";

					missingFeatures += s_featureNames[feature];
				}
			}

			const Nz::GpuDeviceInfo& deviceInfo = gpuDevice.GetDeviceInfo();
			Nz::MessageBox requestBox(Nz::MessageBoxType::Error, "Missing GPU features",
				Nz::Format(
					"Your GPU ({}) doesn't seem to support mandatory features for the game (missing {} support).\n"
					"This is required for the game, try to update your drivers.{}",
					deviceInfo.name,
					missingFeatures,
					(deviceInfo.type == Nz::GpuDeviceType::Integrated) ? "\nThe detected GPU seems to be integrated, try to use a dedicated GPU if possible.": ""
				)
			);

			requestBox.AddButton(0, Nz::MessageBoxStandardButton::Close);

			requestBox.Show();
			GetApp().Quit();
			return;
		}

		if (CheckAssets())
		{
			auto& commandLineParams = GetApp().GetCommandLineParameters();

			SetupWindow();
			SetupWorld();
			auto& swapchain = SetupSwapchain();

			m_imguiRuntime.emplace(*m_window, swapchain);

			// Editor-specific ImGui setup
			ImGui::SetCurrentContext(m_imguiRuntime->GetContext());
			ImGuiIO& io = ImGui::GetIO();
			io.IniFilename = s_imguiConfigFile.data();
			if (!std::filesystem::exists(Nz::Utf8Path(s_imguiConfigFile)))
				ImGui::LoadIniSettingsFromDisk(fmt::format("{}.default", s_imguiConfigFile).c_str());

			// TODO: Find a better place
			tsom::AtmosphereScatteringPipelinePass::Register(*m_world);

			m_renderTarget = std::make_shared<Nz::RenderWindow>(swapchain);
			entt::handle camera2D = SetupCamera();

			auto& editorConfigComponent = GetApp().GetComponent<EditorConfigAppComponent>();
			auto& editorConfig = editorConfigComponent.GetConfig();

			m_fpsLimit = editorConfig.GetIntegerValue<Nz::Int16>(Config::Graphics_FPSLimit);
			m_fpsLimitUpdateSlot.Connect(editorConfig.GetIntegerUpdateSignal(Config::Graphics_FPSLimit), [this](long long newValue)
			{
				m_fpsLimit = Nz::SafeCaster(newValue);
			});

			std::string_view fpsParam;
			if (commandLineParams.GetParameter("fps-limit", &fpsParam))
			{
				if (std::from_chars(fpsParam.data(), fpsParam.data() + fpsParam.size(), m_fpsLimit).ec == std::errc{})
					editorConfig.SetIntegerValue(Config::Graphics_FPSLimit, m_fpsLimit);
				else
					spdlog::error("failed to parse fps-limit parameter (expected an integer, got \"{}\")", fpsParam);
			}
		}
	}

	void EditorAppComponent::Update(Nz::Time elapsedTime)
	{
		m_imguiRuntime->BeginFrame(elapsedTime);

		ImGui::SetCurrentContext(m_imguiRuntime->GetContext());

		if (ImGui::BeginMainMenuBar())
		{
			if (ImGui::BeginMenu("Editor"))
			{
				if (ImGui::MenuItem("Open..."))
				{
					auto& editorConfigComponent = GetApp().GetComponent<EditorConfigAppComponent>();
					auto& editorConfig = editorConfigComponent.GetConfig();

					try
					{
						constexpr std::string_view name = "server_database.db";

						spdlog::info("Loading from {}...", name);
						ServerDatabase serverDatabase(GetApp(), "server_database.db");
						m_editionState = std::make_unique<SystemEditionState>(GetApp(), editorConfig, *m_world, *m_window, *m_blockLibrary, m_renderTarget, std::move(serverDatabase));

						spdlog::info("Loading finished");
					}
					catch (const std::exception& e)
					{
						spdlog::error("failed to open database: {}", e.what());
					}
				}

				if (ImGui::MenuItem("Close", nullptr, false, m_editionState != nullptr))
				{
					m_editionState.reset();
					spdlog::info("Closed database");
				}

				if (ImGui::MenuItem("Save", "Ctrl+S", nullptr, m_editionState != nullptr))
					m_editionState->Save();

				if (ImGui::MenuItem("Quit"))
				{
					GetApp().Quit();
				}

				ImGui::EndMenu();
			}

			if (m_editionState)
				m_editionState->HandleMainMenu();

			ImGui::EndMainMenuBar();
		}

		m_imguiConsole->Draw();

		if (m_editionState)
			m_editionState->Update(elapsedTime);

		m_imguiRuntime->EndFrame();

		// FPS limiting
		if (m_fpsLimit > 0)
		{
			Nz::Time targetDuration = Nz::Time::TickDuration(m_fpsLimit);
			Nz::Time elapsed = m_frameClock.GetElapsedTime();
			if (elapsed < targetDuration)
			{
				Nz::Time sleepTime = targetDuration - elapsed;
				std::this_thread::sleep_for(sleepTime.AsDuration<std::chrono::milliseconds>());
			}
		}
		m_frameClock.Restart();
	}

	bool EditorAppComponent::CheckAssets()
	{
		auto& app = GetApp();
		auto& filesystem = app.GetComponent<Nz::FilesystemAppComponent>();

		m_blockLibrary.emplace(app);
		{
			auto callback = [&](const void* ptr, Nz::UInt64 size)
			{
				m_blockLibrary->LoadFromString(std::string_view(reinterpret_cast<const char*>(ptr), Nz::SafeCast<std::size_t>(size)));
				return true;
			};

			if (!filesystem.GetFileContent("CookedAssets/BlockData.json", callback))
			{
				spdlog::critical("failed to load block data (missing assets)");
				app.Quit();
				return false;
			}

			m_blockLibrary->BuildTexture(*Nz::Graphics::Instance()->GetGpuDevice());
		}

		app.AddComponent<ChunkProcessorLibraryAppComponent>(*m_blockLibrary);

		return true;
	}

	entt::handle EditorAppComponent::SetupCamera()
	{
		entt::handle camera2D = m_world->CreateEntity();
		camera2D.emplace<Nz::NodeComponent>();

		auto& filesystem = GetApp().GetComponent<Nz::FilesystemAppComponent>();
		auto frameGraph = filesystem.Load<Nz::ScriptableFrameGraph>("CookedAssets/Passes/2d.lua");
		frameGraph->SetConfig("ImGui", true);

		auto& cameraComponent = camera2D.emplace<Nz::CameraComponent>(m_renderTarget, frameGraph->Build(), Nz::ProjectionType::Orthographic);
		cameraComponent.UpdateClearColor(Nz::Color(0.f, 0.f, 0.f, 0.f));
		cameraComponent.UpdateRenderMask(Constants::RenderMask2D);
		cameraComponent.UpdateRenderOrder(1);

		return camera2D;
	}

	Nz::WindowSwapchain& EditorAppComponent::SetupSwapchain()
	{
		auto& app = GetApp();

		Nz::SwapchainParameters swapchainParams;

		auto& commandLineParams = app.GetCommandLineParameters();
		if (commandLineParams.HasFlag("no-vsync"))
			swapchainParams.presentMode = { Nz::PresentMode::Mailbox, Nz::PresentMode::Immediate };
		else
			swapchainParams.presentMode = { Nz::PresentMode::RelaxedVerticalSync, Nz::PresentMode::VerticalSync };

		auto& renderSystem = m_world->GetSystem<Nz::RenderSystem>();
		return renderSystem.CreateSwapchain(*m_window, swapchainParams);
	}

	void EditorAppComponent::SetupWindow()
	{
		auto& app = GetApp();

		auto& commandLineParams = app.GetCommandLineParameters();
		auto ParseSize = [&](std::string_view parameterName, unsigned int defaultValue)
		{
			std::string_view param;
			unsigned int size = defaultValue;
			if (commandLineParams.GetParameter(parameterName, &param))
			{
				if (auto err = std::from_chars(param.data(), param.data() + param.size(), size); err.ec != std::errc{} || size == 0)
				{
					spdlog::error("failed to parse {0} commandline parameter ({1}) as a strictly positive number", parameterName, param);
					return defaultValue;
				}
			}

			return size;
		};

		unsigned int windowWidth = ParseSize("width", 1920);
		unsigned int windowHeight = ParseSize("height", 1080);

		auto& windowComponent = app.GetComponent<Nz::WindowingAppComponent>();
		m_window = &windowComponent.CreateWindow(Nz::VideoMode(windowWidth, windowHeight), "This Space Of Mine - Editor");
	}

	void EditorAppComponent::SetupWorld()
	{
		auto& app = GetApp();
		auto& editorConfig = app.GetComponent<EditorConfigAppComponent>();

		auto& ecsComponent = app.GetComponent<Nz::EntitySystemAppComponent>();
		m_world = &ecsComponent.AddWorld<Nz::EnttWorld>();

		// World systems
		m_world->AddSystem<AnimationSystem>();
		m_world->AddSystem<ChunkEntitiesSystem>();
		m_world->AddSystem<LevelOfDetailSystem>(editorConfig.GetConfig());
		m_world->AddSystem<TickSystem>();
		m_world->AddSystem<TransformCopySystem>();
		m_world->AddSystem<Nz::LifetimeSystem>();
		m_world->AddSystem<Nz::RenderSystem>([this](Nz::ElementRendererRegistry& elementRegistry) { return std::make_unique<ClientFramePipeline>(elementRegistry, *m_blockLibrary); });

		Nz::Physics3DSystem::Settings physSettings = Physics::BuildSettings();
		physSettings.stepSize = Constants::TickDuration;

		auto& physicsSystem = m_world->AddSystem<Nz::Physics3DSystem>(std::move(physSettings));
		m_world->AddSystem<PhysicsInterpolationSystem>(physicsSystem);
	}
}
