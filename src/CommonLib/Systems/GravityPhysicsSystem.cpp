// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#include <CommonLib/Systems/GravityPhysicsSystem.hpp>
#include <CommonLib/GravityController.hpp>
#include <Nazara/Physics3D/Components/RigidBody3DComponent.hpp>
#include <Nazara/Physics3D/Systems/Physics3DSystem.hpp>
#include <entt/entt.hpp>

namespace tsom
{
	GravityPhysicsSystem::GravityPhysicsSystem(entt::registry& registry, const GravityController& gravityController, Nz::Physics3DSystem& physSystem) :
	m_registry(registry),
	m_gravityController(gravityController),
	m_physSystem(physSystem)
	{
		m_physSystem.GetPhysWorld().RegisterStepListener(this);
	}

	GravityPhysicsSystem::~GravityPhysicsSystem()
	{
		m_physSystem.GetPhysWorld().UnregisterStepListener(this);
	}

	void GravityPhysicsSystem::PreSimulate(float /*elapsedTime*/)
	{
		for (entt::entity entity : m_physSystem.GetActiveBodyEntities())
		{
			auto& rigidBody = m_registry.get<Nz::RigidBody3DComponent>(entity);

			GravityForce gravityForce = m_gravityController.ComputeGravity(rigidBody.GetPosition());

			rigidBody.AddForce(gravityForce.direction * gravityForce.acceleration * gravityForce.factor * rigidBody.GetMass());
		}
	}
}
