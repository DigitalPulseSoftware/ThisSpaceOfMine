// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#pragma once

#ifndef TSOM_COMMONLIB_CHUNKPROCESSOR_HPP
#define TSOM_COMMONLIB_CHUNKPROCESSOR_HPP

#include <CommonLib/Export.hpp>
#include <CommonLib/BlockIndex.hpp>
#include <CommonLib/EntityProperties.hpp>
#include <Nazara/Math/Vector3.hpp>
#include <NazaraUtils/Result.hpp>
#include <nlohmann/json_fwd.hpp>
#include <memory>
#include <span>
#include <string>
#include <unordered_map>

namespace tsom
{
	class Chunk;

	class TSOM_COMMONLIB_API ChunkProcessor : public std::enable_shared_from_this<ChunkProcessor>
	{
		public:
			struct Property;

			ChunkProcessor() = default;
			ChunkProcessor(const ChunkProcessor&) = delete;
			ChunkProcessor(ChunkProcessor&&) = delete;
			virtual ~ChunkProcessor();

			virtual Nz::Result<void, std::string> Process(Chunk& chunk, const std::unordered_map<std::string, EntityProperty>& properties) const = 0;

			virtual std::span<const Property> GetProperties() const = 0;

			ChunkProcessor& operator=(const ChunkProcessor&) = delete;
			ChunkProcessor& operator=(ChunkProcessor&&) = delete;

			static std::unordered_map<std::string, EntityProperty> PropertiesFromJson(std::span<const Property> properties, const nlohmann::json& propertiesDoc);

			struct BlockTypeProperty
			{
				std::string defaultValue;
			};

			struct BooleanProperty
			{
				bool defaultValue;
			};

			struct FloatProperty
			{
				float defaultValue;
			};

			struct Float2Property
			{
				Nz::Vector2f defaultValue;
			};

			struct Float3Property
			{
				Nz::Vector3f defaultValue;
			};

			struct IntegerProperty
			{
				Nz::Int64 defaultValue;
			};

			struct Property
			{
				std::string name;
				std::variant<BlockTypeProperty, BooleanProperty, FloatProperty, Float2Property, Float3Property, IntegerProperty> propertyData;
			};
	};
}

#include <CommonLib/ChunkProcessor.inl>

#endif // TSOM_COMMONLIB_CHUNKPROCESSOR_HPP
