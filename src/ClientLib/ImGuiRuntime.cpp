// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#include <ClientLib/ImGuiRuntime.hpp>
#include <Nazara/Core/ApplicationBase.hpp>
#include <Nazara/Graphics/Graphics.hpp>
#include <Nazara/Graphics/ImGuiPipelinePass.hpp>
#include <Nazara/Graphics/Material.hpp>
#include <Nazara/Renderer/Plugins/ImGuiPlugin.hpp>
#include <imgui.h>

namespace tsom
{
	ImGuiRuntime::ImGuiRuntime(Nz::Window& window, Nz::WindowSwapchain& swapchain)
	{
		IMGUI_CHECKVERSION();
		m_imguiContext = ImGui::CreateContext();
		ImGuiIO& io = ImGui::GetIO();
		io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
		io.ConfigWindowsMoveFromTitleBarOnly = true;

		Nz::ImGuiPlugin* imgui = Nz::ImGuiPlugin::Instance();
		imgui->SetupContext(m_imguiContext, window);
		imgui->SetupRenderer(m_imguiContext, swapchain);

		Nz::Graphics* graphics = Nz::Graphics::Instance();
		Nz::ImGuiPipelinePass::RegisterPass(graphics->GetFramePipelinePassRegistry(), m_imguiContext);
	}

	ImGuiRuntime::~ImGuiRuntime()
	{
		Nz::ImGuiPlugin* imgui = Nz::ImGuiPlugin::Instance();
		imgui->ShutdownRenderer(m_imguiContext);
		imgui->ShutdownContext(m_imguiContext);
		ImGui::DestroyContext(m_imguiContext);
	}

	void ImGuiRuntime::BeginFrame(Nz::Time elapsedTime)
	{
		Nz::ImGuiPlugin* imgui = Nz::ImGuiPlugin::Instance();
		imgui->NewFrame(m_imguiContext, elapsedTime);

		ImGui::NewFrame();

		ImGuiIO& io = ImGui::GetIO();
		ImGui::DockSpaceOverViewport(0, ImGui::GetMainViewport(), ImGuiDockNodeFlags_PassthruCentralNode);
	}

	void ImGuiRuntime::EndFrame()
	{
		ImGui::Render();
	}
}
