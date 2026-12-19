// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#pragma once

#ifndef TSOM_COMMONLIB_ENTITYCLASS_HPP
#define TSOM_COMMONLIB_ENTITYCLASS_HPP

#include <CommonLib/Export.hpp>
#include <CommonLib/EntityProperties.hpp>
#include <Nazara/Core/ParameterList.hpp>
#include <entt/fwd.hpp>
#include <nlohmann/json_fwd.hpp>
#include <tsl/hopscotch_map.h>
#include <functional>
#include <span>
#include <string>
#include <vector>

namespace tsom
{
	class ClassInstanceComponent;

	class TSOM_COMMONLIB_API EntityClass
	{
		public:
			struct Callbacks;
			struct Property;
			struct RemoteProcedureCall;

			EntityClass(std::string name, std::vector<Property> properties, Callbacks callbacks, std::vector<RemoteProcedureCall> clientRpcs, std::vector<RemoteProcedureCall> serverRpcs, Nz::ParameterList metadata = {});
			EntityClass(const EntityClass&) = delete;
			EntityClass(EntityClass&&) noexcept = default;
			~EntityClass() = default;

			void ActivateEntity(entt::handle entity) const;
			void DestroyEntity(entt::handle entity) const;

			inline Nz::UInt32 FindClientRpc(std::string_view propertyName) const;
			inline Nz::UInt32 FindProperty(std::string_view propertyName) const;
			inline Nz::UInt32 FindServerRpc(std::string_view propertyName) const;

			inline const RemoteProcedureCall& GetClientRpc(Nz::UInt32 rpcIndex) const;
			inline Nz::UInt32 GetClientRpcCount() const;
			inline const Nz::ParameterList& GetMetadata() const;
			inline const std::string& GetName() const;
			inline const std::vector<Property>& GetProperties() const;
			inline const Property& GetProperty(Nz::UInt32 propertyIndex) const;
			inline Nz::UInt32 GetPropertyCount() const;
			inline const RemoteProcedureCall& GetServerRpc(Nz::UInt32 rpcIndex) const;
			inline Nz::UInt32 GetServerRpcCount() const;

			void InitAndActivateEntity(entt::handle entity) const;
			void InitEntity(entt::handle entity) const;

			std::vector<EntityProperty> PropertiesFromJson(const nlohmann::json& propertiesJson) const;
			nlohmann::json PropertiesToJson(std::span<const EntityProperty> properties) const;

			EntityClass& operator=(const EntityClass&) = delete;
			EntityClass& operator=(EntityClass&&) noexcept = default;

			static nlohmann::json PropertyToJson(EntityProperty property);

			struct Callbacks
			{
				std::function<void(entt::handle)> onActivate;
				std::function<void(entt::handle)> onInit;
				std::function<void(entt::handle)> onDestroy;
			};

			struct Property
			{
				std::string name;
				EntityPropertyType type;
				EntityProperty defaultValue;
				bool isArray = false;
				bool isNetworked = false;
			};

			struct RemoteProcedureCall
			{
				std::function<void(entt::handle)> onCalled;
				std::string name;
			};

			static constexpr Nz::UInt32 InvalidIndex = Nz::MaxValue();

		private:
			void PropertiesFromJson(std::vector<EntityProperty>& properties, const nlohmann::json& propertiesJson, std::string_view prefix = "") const;

			std::string m_name;
			std::vector<Property> m_properties;
			std::vector<RemoteProcedureCall> m_clientRpcs;
			std::vector<RemoteProcedureCall> m_serverRpcs;
			tsl::hopscotch_map<std::string, std::size_t, std::hash<std::string_view>, std::equal_to<>> m_clientRpcIndices;
			tsl::hopscotch_map<std::string, std::size_t, std::hash<std::string_view>, std::equal_to<>> m_propertyIndices;
			tsl::hopscotch_map<std::string, std::size_t, std::hash<std::string_view>, std::equal_to<>> m_serverRpcIndices;
			Nz::ParameterList m_metadata;
			Callbacks m_callbacks;
	};
}

#include <CommonLib/EntityClass.inl>

#endif // TSOM_COMMONLIB_ENTITYCLASS_HPP
