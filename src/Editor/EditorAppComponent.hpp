// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#pragma once

#ifndef TSOM_EDITOR_EDITORAPPCOMPONENT_HPP
#define TSOM_EDITOR_EDITORAPPCOMPONENT_HPP

#include <ClientLib/ClientBlockLibrary.hpp>
#include <ClientLib/ImGuiRuntime.hpp>
#include <CommonLib/Systems/GravityPhysicsSystem.hpp>
#include <ServerLib/Database/ServerDatabase.hpp>
#include <Nazara/Core/ApplicationComponent.hpp>
#include <Nazara/Core/Clock.hpp>
#include <Nazara/Core/StateMachine.hpp>
#include <Nazara/Platform/WindowEventHandler.hpp>
#include <Nazara/Widgets/Canvas.hpp>
#include <NazaraUtils/Prerequisites.hpp>
#include <memory>
#include <optional>

namespace Nz
{
	class EnttWorld;
	class RenderTarget;
	class WindowSwapchain;
	class Window;
	class WindowSwapchain;
}

namespace tsom
{
	class ImGuiConsole;
	class SystemEditionState;

	class EditorAppComponent : public Nz::ApplicationComponent
	{
		public:
			EditorAppComponent(Nz::ApplicationBase& app);
			EditorAppComponent(const EditorAppComponent&) = delete;
			EditorAppComponent(EditorAppComponent&&) = delete;
			~EditorAppComponent();

			inline const ClientBlockLibrary& GetBlockLibrary() const;

			void Start();

			void Update(Nz::Time elapsedTime) override;

			EditorAppComponent& operator=(const EditorAppComponent&) = delete;
			EditorAppComponent& operator=(EditorAppComponent&&) = delete;

		private:
			bool CheckAssets();
			entt::handle SetupCamera();
			Nz::WindowSwapchain& SetupSwapchain();
			void SetupWindow();
			void SetupWorld();

			NazaraSlot(Nz::WindowEventHandler, OnDestruction, m_onWindowDestruction);

			std::optional<Nz::Canvas> m_canvas;
			std::optional<ClientBlockLibrary> m_blockLibrary;
			std::optional<ImGuiRuntime> m_imguiRuntime;
			std::shared_ptr<const Nz::RenderTarget> m_renderTarget;
			std::shared_ptr<ImGuiConsole> m_imguiConsole;
			std::unique_ptr<SystemEditionState> m_editionState;
			Nz::Signal<long long>::ConnectionGuard m_fpsLimitUpdateSlot;
			Nz::HighPrecisionClock m_frameClock;
			Nz::Int16 m_fpsLimit;
			Nz::EnttWorld* m_world;
			Nz::Window* m_window;
	};
}

#include <Editor/EditorAppComponent.inl>

#endif // TSOM_EDITOR_EDITORAPPCOMPONENT_HPP
