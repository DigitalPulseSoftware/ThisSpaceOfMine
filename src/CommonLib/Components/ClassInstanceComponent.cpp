// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#include <CommonLib/Components/ClassInstanceComponent.hpp>
#include <CommonLib/EntityClass.hpp>
#include <entt/entt.hpp>
#include <fmt/format.h>

namespace tsom
{
	ClassInstanceComponent::ClassInstanceComponent(std::shared_ptr<const EntityClass> entityClass) :
	m_entityClass(std::move(entityClass))
	{
		std::size_t propertyCount = m_entityClass->GetPropertyCount();

		m_properties.reserve(propertyCount);
		for (std::size_t i = 0; i < propertyCount; ++i)
			m_properties.emplace_back(m_entityClass->GetProperty(i).defaultValue);
	}

	ClassInstanceComponent::ClassInstanceComponent(std::shared_ptr<const EntityClass> entityClass, std::vector<EntityProperty>&& properties) :
	m_entityClass(std::move(entityClass)),
	m_properties(std::move(properties))
	{
		NazaraAssert(m_entityClass->GetPropertyCount() == m_properties.size());
	}

	Nz::UInt32 ClassInstanceComponent::FindClientRpcIndex(std::string_view rpcName) const
	{
		return m_entityClass->FindClientRpc(rpcName);
	}

	Nz::UInt32 ClassInstanceComponent::FindPropertyIndex(std::string_view propertyName) const
	{
		return m_entityClass->FindProperty(propertyName);
	}

	Nz::UInt32 ClassInstanceComponent::GetPropertyIndex(std::string_view propertyName) const
	{
		Nz::UInt32 propertyIndex = FindPropertyIndex(propertyName);
		if (propertyIndex == EntityClass::InvalidIndex)
			throw std::runtime_error(fmt::format("invalid property {}", propertyName));

		return propertyIndex;
	}

	void ClassInstanceComponent::TriggerClientRpc(Nz::UInt32 rpcIndex, ServerPlayer* targetPlayer)
	{
		OnClientRpc(this, rpcIndex, targetPlayer);
	}

	void ClassInstanceComponent::UpdateClass(std::shared_ptr<const EntityClass> entityClass)
	{
		m_entityClass = std::move(entityClass);

		// TODO: Handle possible properties changes
	}

	void ClassInstanceComponent::UpdateProperties(std::span<EntityProperty> properties)
	{
		NazaraAssert(m_properties.size() == properties.size());
		for (std::size_t propertyIndex = 0; propertyIndex < m_properties.size(); ++propertyIndex)
			UpdateProperty(propertyIndex, properties[propertyIndex]); //< Will check for change
	}

	void ClassInstanceComponent::TriggerDestructionCallback(entt::handle entity)
	{
		if (ClassInstanceComponent* classInstance = entity.try_get<ClassInstanceComponent>())
			classInstance->GetClass()->DestroyEntity(entity);
	}
}
