// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#include <ServerLib/Components/ServerEnvironmentSwitchComponent.hpp>
#include <CommonLib/EntityReference.hpp>
#include <CommonLib/Components/ChunkContainerComponent.hpp>
#include <CommonLib/Components/ClassInstanceComponent.hpp>
#include <CommonLib/Components/DistributionComponent.hpp>
#include <CommonLib/Components/ScriptedEntityComponent.hpp>
#include <CommonLib/Components/TickComponent.hpp>
#include <ServerLib/ServerEnvironment.hpp>
#include <ServerLib/Components/AtmosphereExchanger.hpp>
#include <ServerLib/Components/AtmosphereMonitor.hpp>
#include <ServerLib/Components/DatabaseComponent.hpp>
#include <ServerLib/Components/NetworkedComponent.hpp>
#include <ServerLib/Systems/NetworkedEntitiesSystem.hpp>
#include <Nazara/Core/Components/DisabledComponent.hpp>
#include <Nazara/Core/Components/LifetimeComponent.hpp>
#include <Nazara/Core/Components/NodeComponent.hpp>
#include <Nazara/Physics3D/RigidBody3D.hpp>
#include <Nazara/Physics3D/Components/RigidBody3DComponent.hpp>

namespace tsom
{
	entt::handle ServerEnvironmentSwitchComponent::Switch(entt::handle oldEntity, ServerEnvironment* previousEnvironment, ServerEnvironment* newEnvironment, const EnvironmentTransform& relativeTransform)
	{
		auto& previousNode = oldEntity.get<Nz::NodeComponent>();
		auto& previousClassInstance = oldEntity.get<ClassInstanceComponent>();

		Nz::Vector3f entityPosition = previousNode.GetPosition();
		Nz::Quaternionf entityRotation = previousNode.GetRotation();

		entt::handle newEntity = newEnvironment->CreateEntity();
		newEntity.emplace<Nz::NodeComponent>(relativeTransform.Translate(entityPosition), relativeTransform.Rotate(entityRotation));
		newEntity.emplace<ClassInstanceComponent>(previousClassInstance.GetClass(), std::move(previousClassInstance).GetProperties());

		if (NetworkedComponent* networkComponent = oldEntity.try_get<NetworkedComponent>())
		{
			auto& networkedSystem = previousEnvironment->GetWorld().GetSystem<NetworkedEntitiesSystem>();

			// ForgetEntity returns true if the entity was still pending and should be created
			// if entity already exists on player visibility (should signal creation = false), we should notify its environment update too
			// FIXME: This could cause an issue if a player were to join at this moment, that signal should be per-player
			bool shouldCreate = networkedSystem.ForgetEntity(oldEntity) && networkComponent->ShouldSignalCreation();

			newEntity.emplace<NetworkedComponent>(shouldCreate);
			if (!shouldCreate)
			{
				previousEnvironment->ForEachPlayer([&](ServerPlayer& serverPlayer)
				{
					auto& visibilityHandler = serverPlayer.GetVisibilityHandler();
					visibilityHandler.UpdateEntityEnvironment(*newEnvironment, oldEntity, newEntity);
				});
			}
		}

		if (Nz::RigidBody3DComponent* rigidBodyComponent = oldEntity.try_get<Nz::RigidBody3DComponent>())
		{
			auto [linearVel, angularVel] = rigidBodyComponent->GetLinearAndAngularVelocity();

			Nz::RigidBody3D::Settings physicsSettings = rigidBodyComponent->GetSettings();
			if (rigidBodyComponent->IsDynamic())
			{
				auto& dynamicPhysicsSettings = std::get<Nz::RigidBody3D::DynamicSettings>(physicsSettings);
				dynamicPhysicsSettings.position = entityPosition;
				dynamicPhysicsSettings.rotation = entityRotation;
				dynamicPhysicsSettings.linearVelocity = relativeTransform.Rotate(dynamicPhysicsSettings.linearVelocity);
				dynamicPhysicsSettings.angularVelocity = relativeTransform.Rotate(dynamicPhysicsSettings.angularVelocity);
			}
			else
			{
				auto& staticPhysicsSettings = std::get<Nz::RigidBody3D::StaticSettings>(physicsSettings);
				staticPhysicsSettings.position = entityPosition;
				staticPhysicsSettings.rotation = entityRotation;
			}

			newEntity.emplace<Nz::RigidBody3DComponent>(physicsSettings, rigidBodyComponent->GetReplicationMode());
		}

		if (AtmosphereExchanger* atmosphereExchanger = oldEntity.try_get<AtmosphereExchanger>())
			newEntity.emplace<AtmosphereExchanger>(*atmosphereExchanger);

		if (AtmosphereMonitor* atmosphereMonitor = oldEntity.try_get<AtmosphereMonitor>())
			newEntity.emplace<AtmosphereMonitor>(*atmosphereMonitor);

		if (ChunkContainerComponent* chunkContainer = oldEntity.try_get<ChunkContainerComponent>())
		{
			auto& newChunkContainer = newEntity.emplace<ChunkContainerComponent>(std::move(*chunkContainer));
			for (auto& chunkEntitiesPtr : newChunkContainer.chunkEntities)
			{
				if (chunkEntitiesPtr)
					chunkEntitiesPtr->SetParentEntity(newEntity);
			}
		}

		if (DistributionComponent* distributionComponent = oldEntity.try_get<DistributionComponent>())
			newEntity.emplace<DistributionComponent>(std::move(*distributionComponent));

		if (ScriptedEntityComponent* scriptedEntityComponent = oldEntity.try_get<ScriptedEntityComponent>())
		{
			sol::state_view state(scriptedEntityComponent->entityTable.lua_state());

			// Create a new handle so that previous is still accessible
			auto& scriptedEntity = newEntity.emplace<ScriptedEntityComponent>();
			scriptedEntity.classMetatable = scriptedEntityComponent->classMetatable;
			scriptedEntity.entityTable = state.create_table();
			scriptedEntity.entityTable[sol::metatable_key] = scriptedEntity.classMetatable;
			scriptedEntity.entityTable["_Entity"] = EntityReference(newEntity);
		}

		if (ServerEnvironmentSwitchComponent* envSwitchComponent = oldEntity.try_get<ServerEnvironmentSwitchComponent>())
			newEntity.emplace<ServerEnvironmentSwitchComponent>(*envSwitchComponent);

		if (TickComponent* tickComponent = oldEntity.try_get<TickComponent>())
			newEntity.emplace<TickComponent>(*tickComponent);

		if (DatabaseComponent* databaseComponent = oldEntity.try_get<DatabaseComponent>())
			newEntity.emplace<DatabaseComponent>(databaseComponent->uniqueId); // don't copy database planet id!

		if (Nz::LifetimeComponent* lifetimeComponent = oldEntity.try_get<Nz::LifetimeComponent>())
			newEntity.emplace<Nz::LifetimeComponent>(lifetimeComponent->GetRemainingLifeTime());

		// Disable old entity to not take it into account in the callbacks (for example when changing root environment)
		oldEntity.emplace<Nz::DisabledComponent>();

		if (handleEnvironmentSwitch)
			handleEnvironmentSwitch(oldEntity, newEntity, relativeTransform);

		OnEntitySwitchedEnvironment(oldEntity, newEntity, newEnvironment, relativeTransform);

		// Update EntityReference after callbacks have been triggered
		if (EntityReference::HandleOwner* handleOwner = oldEntity.try_get<EntityReference::HandleOwner>())
		{
			auto& newHandleOwner = newEntity.emplace<EntityReference::HandleOwner>();
			newHandleOwner.handleData = std::move(handleOwner->handleData);
			newHandleOwner.handleData->entity = newEntity;
		}

		// Don't call destroy event here
		oldEntity.destroy();

		return newEntity;
	}
}
