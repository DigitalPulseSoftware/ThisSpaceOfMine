// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#include <ClientLib/ClientAssetLibraryAppComponent.hpp>
#include <ClientLib/GpuTransferAppComponent.hpp>
#include <ClientLib/Logger.hpp>
#include <CommonLib/Logger.hpp>
#include <CommonLib/UpdaterAppComponent.hpp>
#include <Game/GameAppComponent.hpp>
#include <Game/GameConfigAppComponent.hpp>
#include <Nazara/Audio/Audio.hpp>
#include <Nazara/Core/Application.hpp>
#include <Nazara/Core/EntitySystemAppComponent.hpp>
#include <Nazara/Core/FilesystemAppComponent.hpp>
#include <Nazara/Core/PluginManagerAppComponent.hpp>
#include <Nazara/Core/TaskSchedulerAppComponent.hpp>
#include <Nazara/Core/Plugins/AssimpPlugin.hpp>
#include <Nazara/Graphics/Graphics.hpp>
#include <Nazara/Graphics/Plugins/ScriptableFrameGraphPlugin.hpp>
#include <Nazara/Network/Network.hpp>
#include <Nazara/Network/WebServiceAppComponent.hpp>
#include <Nazara/Physics3D/Physics3D.hpp>
#include <Nazara/Platform/WindowingAppComponent.hpp>
#include <Nazara/Renderer/GpuSwitch.hpp>
#include <Nazara/Renderer/Plugins/ImGuiPlugin.hpp>
#include <Nazara/Widgets/Widgets.hpp>
#include <Main/Main.hpp>
#include <spdlog/spdlog.h>

NAZARA_REQUEST_DEDICATED_GPU()

int GameMain(int argc, char* argv[])
{
	tsom::SetupSharedLogger(spdlog::default_logger());
	tsom::SetupClientLogger(spdlog::default_logger());

	// Engine setup
	Nz::Application<Nz::Audio, Nz::Graphics, Nz::Physics3D, Nz::Network, Nz::Widgets> app(argc, argv);

	Nz::PluginManagerAppComponent& pluginManager = app.AddComponent<Nz::PluginManagerAppComponent>();
	pluginManager.Load<Nz::AssimpPlugin>();
	pluginManager.Load<Nz::ImGuiPlugin>();
	pluginManager.Load<Nz::ScriptableFrameGraphPlugin>();

	app.AddComponent<Nz::EntitySystemAppComponent>();
	app.AddComponent<Nz::FilesystemAppComponent>();
	app.AddComponent<Nz::TaskSchedulerAppComponent>();
	app.AddComponent<Nz::WindowingAppComponent>();

	// Game setup
	auto& assets = app.AddComponent<tsom::ClientAssetLibraryAppComponent>();
	auto& gameConfig = app.AddComponent<tsom::GameConfigAppComponent>();

	app.AddComponent<tsom::GpuTransferAppComponent>(gameConfig.GetConfig(), *Nz::Graphics::Instance()->GetGpuDevice());

	// Create GameAppComponent before WebService for destruction order
	auto& game = app.AddComponent<tsom::GameAppComponent>();

	try
	{
		app.AddComponent<Nz::WebServiceAppComponent>();
		app.AddComponent<tsom::UpdaterAppComponent>(gameConfig.GetConfig());
	}
	catch (const std::exception& e)
	{
		spdlog::error("failed to enable web services (login and update will be disabled): {0}!", e.what());
	}

	if (assets.CheckAssets())
		game.Start();

	return app.Run();
}

TSOMMain(GameMain)
