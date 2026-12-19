// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#include <CommonLib/ChunkProcessor.hpp>
#include <CommonLib/Utility/JsonSerialization.hpp>
#include <nlohmann/json.hpp>

namespace tsom
{
	ChunkProcessor::~ChunkProcessor() = default;

	std::unordered_map<std::string, EntityProperty> ChunkProcessor::PropertiesFromJson(std::span<const Property> properties, const nlohmann::json& propertiesDoc)
	{
		std::unordered_map<std::string, EntityProperty> propertyValues;

		for (const auto& property : properties)
		{
			const nlohmann::json* value = &propertiesDoc;
			Nz::SplitString(property.name, ".", [&](std::string_view part)
			{
				auto it = value->find(part);
				if (it == value->end() || it->is_null())
				{
					value = nullptr;
					return false;
				}

				value = &*it;
				return true;
			});

			std::visit(Nz::Overloaded
			{
				[&](const ChunkProcessor::BlockTypeProperty& blockTypeProperty)
				{
					propertyValues[property.name] = EntityPropertySingleValue<EntityPropertyType::String>(value ? value->get<std::string>() : blockTypeProperty.defaultValue);
				},
				[&](const ChunkProcessor::BooleanProperty& boolProperty)
				{
					propertyValues[property.name] = EntityPropertySingleValue<EntityPropertyType::Bool>(value ? value->get<bool>() : boolProperty.defaultValue);
				},
				[&](const ChunkProcessor::FloatProperty& floatProperty)
				{
					propertyValues[property.name] = EntityPropertySingleValue<EntityPropertyType::Float>(value ? value->get<float>() : floatProperty.defaultValue);
				},
				[&](const ChunkProcessor::Float2Property& float2Property)
				{
					propertyValues[property.name] = EntityPropertySingleValue<EntityPropertyType::Float2>(value ? value->get<Nz::Vector2f>() : float2Property.defaultValue);
				},
				[&](const ChunkProcessor::Float3Property& float3Property)
				{
					propertyValues[property.name] = EntityPropertySingleValue<EntityPropertyType::Float3>(value ? value->get<Nz::Vector3f>() : float3Property.defaultValue);
				},
				[&](const ChunkProcessor::IntegerProperty& integerProperty)
				{
					propertyValues[property.name] = EntityPropertySingleValue<EntityPropertyType::Integer>(value ? value->get<Nz::Int64>() : integerProperty.defaultValue);
				}
			}, property.propertyData);
		}

		return propertyValues;
	}
}
