// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#include <ClientLib/ClientAssetLibraryAppComponent.hpp>
#include <ClientLib/GpuTransferAppComponent.hpp>
#include <ClientLib/Logger.hpp>
#include <CommonLib/Logger.hpp>
#include <Editor/EditorAppComponent.hpp>
#include <Editor/EditorConfigAppComponent.hpp>
#include <ServerLib/Logger.hpp>
#include <Nazara/Core/Application.hpp>
#include <Nazara/Core/EntitySystemAppComponent.hpp>
#include <Nazara/Core/FilesystemAppComponent.hpp>
#include <Nazara/Core/PluginManagerAppComponent.hpp>
#include <Nazara/Core/TaskSchedulerAppComponent.hpp>
#include <Nazara/Core/Plugins/AssimpPlugin.hpp>
#include <Nazara/Graphics/Graphics.hpp>
#include <Nazara/Graphics/Plugins/ScriptableFrameGraphPlugin.hpp>
#include <Nazara/Physics3D/Physics3D.hpp>
#include <Nazara/Platform/WindowingAppComponent.hpp>
#include <Nazara/Renderer/GpuSwitch.hpp>
#include <Nazara/Renderer/Plugins/ImGuiPlugin.hpp>
#include <Nazara/Widgets/Widgets.hpp>
#include <Main/Main.hpp>

NAZARA_REQUEST_DEDICATED_GPU()

int EditorMain(int argc, char* argv[])
{
	tsom::SetupClientLogger(spdlog::default_logger());
	tsom::SetupSharedLogger(spdlog::default_logger());
	tsom::SetupServerLogger(spdlog::default_logger());

	// Engine setup
	Nz::Application<Nz::Graphics, Nz::Physics3D, Nz::Widgets> app(argc, argv);

	Nz::PluginManagerAppComponent& pluginManager = app.AddComponent<Nz::PluginManagerAppComponent>();
	pluginManager.Load<Nz::AssimpPlugin>();
	pluginManager.Load<Nz::ImGuiPlugin>();
	pluginManager.Load<Nz::ScriptableFrameGraphPlugin>();

	app.AddComponent<Nz::EntitySystemAppComponent>();
	app.AddComponent<Nz::FilesystemAppComponent>();
	app.AddComponent<Nz::TaskSchedulerAppComponent>();
	app.AddComponent<Nz::WindowingAppComponent>();

	// Editor setup
	auto& assets = app.AddComponent<tsom::ClientAssetLibraryAppComponent>();
	auto& editorConfig = app.AddComponent<tsom::EditorConfigAppComponent>();

	// Create EditorAppComponent before WebService for destruction order
	app.AddComponent<tsom::GpuTransferAppComponent>(editorConfig.GetConfig(), *Nz::Graphics::Instance()->GetGpuDevice());

	auto& editor = app.AddComponent<tsom::EditorAppComponent>();

	if (assets.CheckAssets())
		editor.Start();

	return app.Run();
}

TSOMMain(EditorMain)
