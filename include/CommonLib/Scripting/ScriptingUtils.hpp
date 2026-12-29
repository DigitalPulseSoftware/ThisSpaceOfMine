// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#pragma once

#ifndef TSOM_COMMONLIB_SCRIPTING_SCRIPTINGUTILS_HPP
#define TSOM_COMMONLIB_SCRIPTING_SCRIPTINGUTILS_HPP

#include <CommonLib/Export.hpp>
#include <entt/fwd.hpp>
#include <sol/sol.hpp>

namespace Nz
{
	class BoxCollider3D;
	class Collider3D;
	class InstancedRenderable;
	class Model;
	class Node;
	class NodeComponent;
	class PhysBody3D;
	class PhysCharacter3D;
	class PhysCharacter3DComponent;
	class RigidBody3D;
	class RigidBody3DComponent;
	class Submesh;
	class SkeletalMesh;
	class StaticMesh;
	class SoundBuffer;
	class SoundDataSource;
	class TranslatedRotatedCollider3D;
}

SOL_BASE_CLASSES(Nz::BoxCollider3D, Nz::Collider3D);
SOL_BASE_CLASSES(Nz::TranslatedRotatedCollider3D, Nz::Collider3D);
SOL_BASE_CLASSES(Nz::NodeComponent, Nz::Node);
SOL_BASE_CLASSES(Nz::PhysCharacter3D, Nz::PhysBody3D);
SOL_BASE_CLASSES(Nz::PhysCharacter3DComponent, Nz::PhysCharacter3D);
SOL_BASE_CLASSES(Nz::RigidBody3D, Nz::PhysBody3D);
SOL_BASE_CLASSES(Nz::RigidBody3DComponent, Nz::RigidBody3D);
SOL_BASE_CLASSES(Nz::Model, Nz::InstancedRenderable);
SOL_BASE_CLASSES(Nz::SkeletalMesh, Nz::Submesh);
SOL_BASE_CLASSES(Nz::StaticMesh, Nz::Submesh);
SOL_BASE_CLASSES(Nz::SoundBuffer, Nz::SoundDataSource);
SOL_DERIVED_CLASSES(Nz::Collider3D, Nz::BoxCollider3D, Nz::TranslatedRotatedCollider3D);
SOL_DERIVED_CLASSES(Nz::InstancedRenderable, Nz::Model);
SOL_DERIVED_CLASSES(Nz::Node, Nz::NodeComponent);
SOL_DERIVED_CLASSES(Nz::PhysBody3D, Nz::PhysCharacter3D, Nz::RigidBody3D);
SOL_DERIVED_CLASSES(Nz::PhysCharacter3D, Nz::PhysCharacter3DComponent);
SOL_DERIVED_CLASSES(Nz::RigidBody3D, Nz::RigidBody3DComponent);
SOL_DERIVED_CLASSES(Nz::SoundDataSource, Nz::SoundBuffer);
SOL_DERIVED_CLASSES(Nz::Submesh, Nz::SkeletalMesh, Nz::StaticMesh);

namespace tsom
{
	TSOM_COMMONLIB_API entt::handle AssertScriptEntity(sol::table entityTable);
	TSOM_COMMONLIB_API entt::handle RetrieveScriptEntity(sol::table entityTable);

	template<typename... Args> [[noreturn]] void TriggerLuaError(lua_State* L, const char* format, Args&&... args);
	[[noreturn]] TSOM_COMMONLIB_API void TriggerLuaError(lua_State* L, const std::string& errMessage);
	[[noreturn]] TSOM_COMMONLIB_API void TriggerLuaArgError(lua_State* L, int argIndex, const char* errMessage);
	[[noreturn]] TSOM_COMMONLIB_API void TriggerLuaArgError(lua_State* L, int argIndex, const std::string& errMessage);

	template<typename F> auto LuaFunction(F funcPtr);
}

#include <CommonLib/Scripting/ScriptingUtils.inl>

#endif // TSOM_COMMONLIB_SCRIPTING_SCRIPTINGUTILS_HPP
