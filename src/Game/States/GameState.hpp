// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#pragma once

#ifndef TSOM_GAME_STATES_GAMESTATE_HPP
#define TSOM_GAME_STATES_GAMESTATE_HPP

#include <ClientLib/ClientSessionHandler.hpp>
#include <ClientLib/GameInterface.hpp>
#include <CommonLib/ConsoleExecutor.hpp>
#include <CommonLib/NetworkReactor.hpp>
#include <CommonLib/Components/ClassInstanceComponent.hpp>
#include <Game/States/WidgetState.hpp>
#include <Nazara/Core/State.hpp>
#include <Nazara/Core/Time.hpp>
#include <Nazara/Core/TimerManager.hpp>
#include <Nazara/Math/Box.hpp>
#include <Nazara/Math/EulerAngles.hpp>
#include <Nazara/Platform/WindowEventHandler.hpp>
#include <Nazara/TextRenderer/RichTextDrawer.hpp>
#include <Nazara/TextRenderer/SimpleTextDrawer.hpp>
#include <Nazara/Widgets/Canvas.hpp>
#include <entt/entt.hpp>
#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace Nz
{
	class DebugDrawer;
	class LabelWidget;
	class ScriptableFrameGraph;
	class SimpleLabelWidget;
}

namespace tsom
{
	class BlockSelectionBar;
	class Chatbox;
	class Console;
	class EscapeMenu;
	struct StateData;
	class ToolBase;
	class ToolMenu;

	class GameState : public WidgetState, public GameInterface
	{
		public:
			GameState(std::shared_ptr<StateData> stateData);
			GameState(const GameState&) = delete;
			GameState(GameState&&) = delete;
			~GameState();

			Nz::ApplicationBase& GetApplication() override;
			BlockSelectionBar* GetBlockSelectionBar() const override;
			entt::handle GetCamera2DEntity() override;
			entt::handle GetCamera3DEntity() override;
			Nz::Canvas* GetCanvas() override;
			ConfigFile& GetConfig() override;
			entt::handle GetControlledEntity() override;
			Nz::DebugDrawer* GetDebugDrawer() override;
			const EntityRegistry& GetEntityRegistry() const override;
			NetworkSession* GetNetworkSession() override;
			Nz::EnttWorld& GetWorld() override;
			std::optional<Physics::RaycastHit> RaycastQuery() const override;
			void UpdateMouseLock() override;

			// StateMachine
			void Enter(Nz::StateMachine& fsm) override;
			void Leave(Nz::StateMachine& fsm) override;
			bool Update(Nz::StateMachine& fsm, Nz::Time elapsedTime) override;

			GameState& operator=(const GameState&) = delete;
			GameState& operator=(GameState&&) = delete;

		private:
			enum class CameraMode
			{
				Firstperson,
				Thirdperson,
				ThirdpersonRear,

				First = Firstperson,
				Last = ThirdpersonRear
			};

			enum class ToolMode
			{
				None,
				Block,
				PlaceEntity,
				RemoveEntity,
				Connection,
				Grab,

				First = None,
				Last = Grab
			};

			void BindControlledEntitySignals();
			void LayoutWidgets(const Nz::Vector2f& newSize) override;
			void RefreshPlayerListWidget();
			Nz::Vector3f RaycastCamera(const Nz::Vector3f& from, const Nz::Vector3f& to);
			void OnTick(Nz::Time elapsedTime, bool lastTick);
			void SendInputs();
			void UpdateGraphicsSettings(bool applyPipeline);
			void UpdateHealthAndOxygenText();

			NazaraSlot(ClassInstanceComponent, OnPropertyUpdate, m_controlledEntityPropertyUpdate);
			NazaraSlot(ClientSessionHandler, OnChatMessage, m_onChatMessage);
			NazaraSlot(ClientSessionHandler, OnConsoleOutput, m_onConsoleOutput);
			NazaraSlot(ClientSessionHandler, OnControlledEntityChanged, m_onControlledEntityChanged);
			NazaraSlot(ClientSessionHandler, OnControlledEntityStateUpdate, m_onControlledEntityStateUpdate);
			NazaraSlot(ClientSessionHandler, OnControlledShip, m_onControlledShip);
			NazaraSlot(ClientSessionHandler, OnControlledShipFinished, m_onControlledShipFinished);
			NazaraSlot(ClientSessionHandler, OnDebugDrawLineList, m_onDebugDrawLineList);
			NazaraSlot(ClientSessionHandler, OnPlayerChatMessage, m_onPlayerChatMessage);
			NazaraSlot(ClientSessionHandler, OnPlayerJoined, m_onPlayerJoined);
			NazaraSlot(ClientSessionHandler, OnPlayerLeave, m_onPlayerLeave);
			NazaraSlot(ClientSessionHandler, OnPlayerNameUpdate, m_onPlayerNameUpdate);
			NazaraSlot(ClientSessionHandler, OnPlayerListUpdated, m_onPlayerListUpdated);
			NazaraSlot(Nz::Canvas, OnUnhandledKeyPressed, m_onUnhandledKeyPressed);
			NazaraSlot(Nz::Canvas, OnUnhandledKeyReleased, m_onUnhandledKeyReleased);
			NazaraSlot(Nz::Canvas, OnUnhandledMouseButtonPressed, m_mouseButtonReleasedSlot);
			NazaraSlot(Nz::Canvas, OnUnhandledMouseMoved, m_mouseMovedSlot);
			NazaraSlot(Nz::Canvas, OnUnhandledMouseWheelMoved, m_mouseWheelMovedSlot);

			Nz::Signal<long long>::ConnectionGuard m_onGraphicsSunShadowMapSizeUpdatedSlot;

			struct DebugDrawLines
			{
				std::size_t environmentId;
				std::vector<Nz::Vector3f> vertices;
				Nz::Color color;
				Nz::Quaternionf rotation;
				Nz::Time duration;
			};

			struct DebugOverlay
			{
				Nz::LabelWidget* label = nullptr;
				Nz::SimpleTextDrawer textDrawer;
				NetworkReactor::PeerInfo peerInfo;
				unsigned int mode = 0;
			};

			struct HealthOxygen
			{
				Nz::RichTextDrawer textDrawer;
				std::shared_ptr<Nz::TextSprite> textSprite;
				entt::handle entity;
			};

			struct InputRotation
			{
				InputIndex inputIndex;
				Nz::EulerAnglesf inputRotation;
			};

			struct PilotedShip
			{
				entt::handle exteriorEntity;
				entt::handle interiorEntity;
			};

			std::optional<ConsoleExecutor> m_consoleExecutor;
			std::optional<PilotedShip> m_pilotedShip;
			std::shared_ptr<DebugOverlay> m_debugOverlay; 
			std::size_t m_toolIndex;
			std::shared_ptr<Nz::ScriptableFrameGraph> m_frameGraph;
#ifdef TSOM_DEV_TOOLS
			std::unique_ptr<ToolBase> m_cameraTool;
#endif
			std::vector<InputRotation> m_predictedInputRotations;
			std::vector<std::unique_ptr<ToolBase>> m_tools;
			tsl::hopscotch_map<Nz::UInt64, DebugDrawLines> m_debugDrawLines;
			entt::handle m_cameraEntity;
			entt::handle m_controlledEntity;
			entt::handle m_crosshairEntity;
			entt::handle m_skyboxEntity;
			entt::handle m_sunLightEntity;
			entt::handle m_targetEntity;
			Nz::Boxf m_shipAABB;
			Nz::DegreeAnglef m_targetCameraFOV;
			Nz::EulerAnglesf m_incomingCameraRotation;  //< Accumulated rotation from inputs (will be applied on inputs)
			Nz::EulerAnglesf m_predictedCameraRotation; //< Rotation sent to the server but not yet acknowledged
			Nz::EulerAnglesf m_remainingCameraRotation; //< Remaining rotation to send to the server (in case we rotate too fast)
			Nz::Quaternionf m_currentShipRotation;
			Nz::Quaternionf m_referenceRotation;
			Nz::Quaternionf m_shipReferenceRotation;
			Nz::Quaternionf m_targetShipRotation;
			Nz::Quaternionf m_upCorrection;
			Nz::Time m_tickAccumulator;
			Nz::Time m_tickDuration;
			Nz::TimerManager m_timerManager;
			Nz::UInt8 m_nextInputIndex;
			CameraMode m_cameraMode;
			HealthOxygen m_healthOxygen;
			Nz::LabelWidget* m_playerListWidget;
			Nz::SimpleLabelWidget* m_interactionLabel;
			BlockSelectionBar* m_blockSelectionBar;
			Chatbox* m_chatBox;
			Console* m_localConsole;
			Console* m_remoteConsole;
			EscapeMenu* m_escapeMenu;
			ToolMenu* m_toolsMenu;
			bool m_isMouseLocked;
			float m_currentCameraDistance;
			float m_defaultCameraDistance;
			float m_targetCameraDistance;
	};
}

#include <Game/States/GameState.inl>

#endif // TSOM_GAME_STATES_GAMESTATE_HPP
