// Copyright (C) 2024 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#include <ClientLib/Scripting/ClientScriptingLibrary.hpp>
#include <ClientLib/ClientAssetLibraryAppComponent.hpp>
#include <ClientLib/ClientSessionHandler.hpp>
#include <CommonLib/Scripting/ScriptingUtils.hpp>
#include <Nazara/Core/ApplicationBase.hpp>
#include <Nazara/Core/FilesystemAppComponent.hpp>
#include <Nazara/Graphics/MaterialInstance.hpp>
#include <Nazara/Graphics/Model.hpp>
#include <Nazara/Graphics/PredefinedMaterials.hpp>
#include <Nazara/Graphics/TextureAsset.hpp>
#include <Nazara/Graphics/PropertyHandler/TexturePropertyHandler.hpp>
#include <NazaraUtils/FunctionTraits.hpp>
#include <fmt/format.h>
#include <sol/state.hpp>

SOL_BASE_CLASSES(Nz::Model, Nz::InstancedRenderable);
SOL_BASE_CLASSES(Nz::TexturePropertyHandler, Nz::PropertyHandler);
SOL_DERIVED_CLASSES(Nz::InstancedRenderable, Nz::Model);
SOL_DERIVED_CLASSES(Nz::PropertyHandler, Nz::TexturePropertyHandler);

namespace tsom
{
	void ClientScriptingLibrary::Register(sol::state& state)
	{
		state["CLIENT"] = true;
		state["SERVER"] = false;

		RegisterAssetLibrary(state);
		RegisterClientSession(state);
		RegisterMaterialInstance(state);
		RegisterMaterialSettings(state);
		RegisterRenderables(state);
		RegisterRenderStates(state);
		RegisterScripts(state);
		RegisterTexture(state);
	}

	void ClientScriptingLibrary::RegisterAssetLibrary(sol::state& state)
	{
		sol::table assetLibrary = state.create_named_table("AssetLibrary");

		assetLibrary["GetModel"] = LuaFunction([this](std::string_view name)
		{
			auto& clientAsset = m_app.GetComponent<ClientAssetLibraryAppComponent>();
			return clientAsset.GetModel(name);
		});

		assetLibrary["RegisterModel"] = LuaFunction([this](std::string name, std::shared_ptr<Nz::Model> model)
		{
			auto& clientAsset = m_app.GetComponent<ClientAssetLibraryAppComponent>();
			clientAsset.RegisterModel(std::move(name), std::move(model));
		});
	}

	void ClientScriptingLibrary::RegisterClientSession(sol::state& state)
	{
		sol::table sessionLibrary = state.create_named_table("ClientSession");

		sessionLibrary["EnableShipControl"] = LuaFunction([this](bool enable)
		{
			m_sessionHandler.EnableShipControl(enable);
		});
	}

	void ClientScriptingLibrary::RegisterMaterialInstance(sol::state& state)
	{
		state.new_enum<Nz::MaterialType>("MaterialType",
		{
			{ "Basic", Nz::MaterialType::Basic },
			{ "Phong", Nz::MaterialType::Phong },
			{ "PhysicallyBased", Nz::MaterialType::PhysicallyBased }
		});

		state.new_enum<Nz::MaterialInstancePreset>("MaterialInstancePreset",
		{
			{ "Default", Nz::MaterialInstancePreset::Default },
			{ "NoDepth", Nz::MaterialInstancePreset::NoDepth },
			{ "Transparent", Nz::MaterialInstancePreset::Transparent }
		});

		state.new_usertype<Nz::MaterialInstance>(
			"MaterialInstance", sol::no_constructor,

			"SetTextureProperty", LuaFunction(Nz::Overload<std::string_view, std::shared_ptr<Nz::TextureAsset>>(&Nz::MaterialInstance::SetTextureProperty)),

			"UpdatePassStates", LuaFunction([](Nz::MaterialInstance& matInstance, std::string_view passName, sol::protected_function callback)
			{
				matInstance.UpdatePassStates(passName, [&](Nz::RenderStates& renderStates)
				{
					auto result = callback(&renderStates);
					if (!result.valid())
					{
						sol::error err = result;
						throw std::runtime_error(fmt::format("callback failed: {}", err.what()));
					}

					return true;
				});
			}),

			"UpdatePassesStates", LuaFunction([](Nz::MaterialInstance& matInstance, sol::protected_function callback)
			{
				matInstance.UpdatePassesStates([&](Nz::RenderStates& renderStates)
				{
					auto result = callback(&renderStates);
					if (!result.valid())
					{
						sol::error err = result;
						throw std::runtime_error(fmt::format("callback failed: {}", err.what()));
					}

					return true;
				});
			}),

			"Instantiate", LuaFunction([this](Nz::MaterialType matType, std::optional<Nz::MaterialInstancePreset> preset)
			{
				return Nz::MaterialInstance::Instantiate(matType, preset.value_or(Nz::MaterialInstancePreset::Default));
			})
		);
	}

	void ClientScriptingLibrary::RegisterMaterialSettings(sol::state& state)
	{
		state.new_enum<Nz::ImageType>("ImageType",
		{
			{ "E1D",       Nz::ImageType::E1D },
			{ "E1D_Array", Nz::ImageType::E1D_Array },
			{ "E2D",       Nz::ImageType::E2D },
			{ "E2D_Array", Nz::ImageType::E2D_Array },
			{ "E3D",       Nz::ImageType::E3D },
			{ "Cubemap",   Nz::ImageType::Cubemap }
		});

		state.new_usertype<Nz::PropertyHandler>("PropertyHandler");

		state.new_usertype<Nz::TexturePropertyHandler>("TexturePropertyHandler",
			sol::no_constructor,
			sol::base_classes, sol::bases<Nz::PropertyHandler>(),
			sol::meta_function::construct, sol::factories(
				LuaFunction([](std::string propertyName) { return std::make_unique<Nz::TexturePropertyHandler>(std::move(propertyName)); }),
				LuaFunction([](std::string propertyName, std::string optionName) { return std::make_unique<Nz::TexturePropertyHandler>(std::move(propertyName), std::move(optionName)); }),
				LuaFunction([](std::string propertyName, std::string samplerTag, std::string optionName) { return std::make_unique<Nz::TexturePropertyHandler>(std::move(propertyName), std::move(samplerTag), std::move(optionName)); })
			)
		);

		state.new_usertype<Nz::MaterialSettings>("MaterialSettings",
			"AddPass", LuaFunction(Nz::Overload<std::string_view, Nz::MaterialPass>(&Nz::MaterialSettings::AddPass)),
			//"AddPropertyHandler", &Nz::MaterialSettings::AddPropertyHandler, // FIXME: LuaFunction
			"AddTextureProperty", sol::overload(
				LuaFunction(Nz::Overload<std::string, Nz::ImageType>(&Nz::MaterialSettings::AddTextureProperty)),
				LuaFunction(Nz::Overload<std::string, Nz::ImageType, std::shared_ptr<Nz::TextureAsset>>(&Nz::MaterialSettings::AddTextureProperty)),
				LuaFunction(Nz::Overload<std::string, Nz::ImageType, std::shared_ptr<Nz::TextureAsset>, const Nz::TextureSamplerInfo&>(&Nz::MaterialSettings::AddTextureProperty))
			)
		);

		state.create_named_table("PredefinedMaterials",
			"AddBasicSettings", LuaFunction(&Nz::PredefinedMaterials::AddBasicSettings),
			"AddPbrSettings", LuaFunction(&Nz::PredefinedMaterials::AddPbrSettings),
			"AddPhongSettings", LuaFunction(&Nz::PredefinedMaterials::AddPhongSettings)
		);
	}

	void ClientScriptingLibrary::RegisterRenderables(sol::state& state)
	{
		state.new_usertype<Nz::InstancedRenderable>("InstancedRenderable",
			sol::no_constructor,
			"GetAABB", LuaFunction(&Nz::InstancedRenderable::GetAABB),
			"GetMaterial", LuaFunction(&Nz::InstancedRenderable::GetMaterial),
			"GetMaterialCount", LuaFunction(&Nz::InstancedRenderable::GetMaterialCount)
		);

		state.new_usertype<Nz::Model>("Model",
			sol::no_constructor,
			sol::base_classes, sol::bases<Nz::InstancedRenderable>(),
			"SetMaterial", LuaFunction(&Nz::Model::SetMaterial),
			"Load", LuaFunction([this](std::string assetPath, sol::optional<sol::table> paramOpt)
			{
				Nz::Model::Params params;
				if (paramOpt)
				{
					sol::table& paramTable = *paramOpt;
					params.loadMaterials = paramTable.get_or("loadMaterials", params.loadMaterials);

					if (sol::optional<sol::table> meshParamsOpt = paramTable["mesh"])
					{
						sol::table meshParams = *meshParamsOpt;
						params.mesh.animated = meshParams.get_or("animated", params.mesh.animated);
						params.mesh.center = meshParams.get_or("center", params.mesh.center);
						params.mesh.texCoordOffset = meshParams.get_or("texCoordOffset", params.mesh.texCoordOffset);
						params.mesh.texCoordScale = meshParams.get_or("texCoordScale", params.mesh.texCoordScale);
						params.mesh.vertexDeclaration = meshParams.get_or("vertexDeclaration", params.mesh.vertexDeclaration);
						params.mesh.vertexOffset = meshParams.get_or("vertexOffset", params.mesh.vertexOffset);
						params.mesh.vertexRotation = meshParams.get_or<Nz::EulerAnglesf>("vertexRotation", params.mesh.vertexRotation);
						params.mesh.vertexScale = meshParams.get_or("vertexScale", params.mesh.vertexScale);

						if (sol::optional<sol::protected_function> meshCallback = meshParams["meshCallback"])
						{
							params.meshCallback = [cb = std::move(*meshCallback)](const std::shared_ptr<Nz::Mesh>& mesh) -> Nz::Result<void, Nz::ResourceLoadingError>
							{
								auto result = cb(mesh);
								if (!result.valid())
								{
									sol::error err = result;
									return Nz::Err(Nz::ResourceLoadingError::Unsupported);
								}

								return Nz::Ok();
							};
						}
					}
				}

				auto& fs = m_app.GetComponent<Nz::FilesystemAppComponent>();
				std::shared_ptr<Nz::Model> model = fs.Load<Nz::Model>(assetPath, std::move(params));
				if (!model)
					throw std::runtime_error("failed to load " + assetPath);

				return model;
			})
		);
	}

	void ClientScriptingLibrary::RegisterRenderStates(sol::state& state)
	{
		state.new_enum<Nz::FaceCulling>("FaceCulling",
		{
			{ "Basic", Nz::FaceCulling::Back },
			{ "Front", Nz::FaceCulling::Front },
			{ "FrontAndBack", Nz::FaceCulling::FrontAndBack },
			{ "None", Nz::FaceCulling::None }
		});

		state.new_usertype<Nz::RenderStates>("RenderStates",
			"faceCulling", &Nz::RenderStates::faceCulling,

			"blending",    &Nz::RenderStates::blending,
			"depthBias",   &Nz::RenderStates::depthBias,
			"depthBuffer", &Nz::RenderStates::depthBuffer,
			"depthClamp",  &Nz::RenderStates::depthClamp,
			"depthWrite",  &Nz::RenderStates::depthWrite,
			"scissorTest", &Nz::RenderStates::scissorTest,
			"stencilTest", &Nz::RenderStates::stencilTest,

			"depthBiasConstantFactor", &Nz::RenderStates::depthBiasConstantFactor,
			"depthBiasSlopeFactor", &Nz::RenderStates::depthBiasSlopeFactor,
			"lineWidth", &Nz::RenderStates::lineWidth,
			"pointSize", &Nz::RenderStates::pointSize
		);
	}

	void ClientScriptingLibrary::RegisterScripts(sol::state& state)
	{
		sol::table scriptsLibrary = state.create_named_table("Scripts");

		scriptsLibrary["Reload"] = LuaFunction([this]
		{
			m_sessionHandler.LoadScripts(true);
		});
	}

	void ClientScriptingLibrary::RegisterTexture(sol::state& state)
	{
		state.new_usertype<Nz::TextureAsset>("Texture",
			sol::no_constructor,
			"Load", LuaFunction([this](std::string assetPath)
			{
				auto& fs = m_app.GetComponent<Nz::FilesystemAppComponent>();
				std::shared_ptr<Nz::TextureAsset> texture = fs.Open<Nz::TextureAsset>(assetPath);
				if (!texture)
					throw std::runtime_error("failed to load " + assetPath);

				return texture;
			})
		);
	}

	void ClientScriptingLibrary::RegisterUberShader(sol::state& state)
	{
		/*state.new_usertype<Nz::UberShader>("UberShader",
			sol::meta_function::construct, LuaFunction([]() -> std::shared_ptr<Nz::UberShader>
			{
				
			})
		);*/
	}

	void ClientScriptingLibrary::RegisterVertexDeclaration(sol::state& state)
	{
		state.new_enum<Nz::VertexLayout>("VertexLayout",
		{
			{ "UV_SizeSinCos", Nz::VertexLayout::UV_SizeSinCos },
			{ "XY", Nz::VertexLayout::XY },
			{ "XY_Color", Nz::VertexLayout::XY_Color },
			{ "XY_UV", Nz::VertexLayout::XY_UV },
			{ "XYZ", Nz::VertexLayout::XYZ },
			{ "XYZ_Color", Nz::VertexLayout::XYZ_Color },
			{ "XYZ_Color_UV", Nz::VertexLayout::XYZ_Color_UV },
			{ "XYZ_Normal", Nz::VertexLayout::XYZ_Normal },
			{ "XYZ_Normal_UV", Nz::VertexLayout::XYZ_Normal_UV },
			{ "XYZ_Normal_UV_Tangent", Nz::VertexLayout::XYZ_Normal_UV_Tangent },
			{ "XYZ_Normal_UV_Tangent_Skinning", Nz::VertexLayout::XYZ_Normal_UV_Tangent_Skinning },
			{ "UV_SizeSinCos_Color", Nz::VertexLayout::UV_SizeSinCos_Color },
			{ "XYZ_UV", Nz::VertexLayout::XYZ_UV }
		});

		state.new_usertype<Nz::VertexDeclaration>("VertexDeclaration",
			sol::no_constructor,
			"Get", LuaFunction(&Nz::VertexDeclaration::Get)
		);
	}
}
