// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#pragma once

#ifndef TSOM_CLIENTLIB_RENDERING_SCREENSPACEAMBIENTOCCLUSIONPIPELINEPASS_HPP
#define TSOM_CLIENTLIB_RENDERING_SCREENSPACEAMBIENTOCCLUSIONPIPELINEPASS_HPP

#include <ClientLib/Export.hpp>
#include <Nazara/Core/ParameterList.hpp>
#include <Nazara/Graphics/FramePipelinePass.hpp>
#include <Nazara/Graphics/UberShader.hpp>
#include <Nazara/Renderer/RenderBufferView.hpp>
#include <entt/fwd.hpp>

namespace Nz
{
	class FrameGraph;
	class FramePass;
	class FramePipeline;
	class RenderBufferPool;
	class RenderFrame;
	class RenderPipeline;
	class Texture;
}

namespace tsom
{
	class TSOM_CLIENTLIB_API ScreenSpaceAmbientOcclusionPipelinePass : public Nz::FramePipelinePass
	{
		public:
			ScreenSpaceAmbientOcclusionPipelinePass(PassData& passData, std::string passName, const Nz::ParameterList& parameters);
			ScreenSpaceAmbientOcclusionPipelinePass(const ScreenSpaceAmbientOcclusionPipelinePass&) = delete;
			ScreenSpaceAmbientOcclusionPipelinePass(ScreenSpaceAmbientOcclusionPipelinePass&&) = delete;
			~ScreenSpaceAmbientOcclusionPipelinePass() = default;

			void Prepare(FrameData& frameData) override;

			Nz::FramePass& RegisterToFrameGraph(Nz::FrameGraph& frameGraph, const PassInputOuputs& inputOuputs) override;

			ScreenSpaceAmbientOcclusionPipelinePass& operator=(const ScreenSpaceAmbientOcclusionPipelinePass&) = delete;
			ScreenSpaceAmbientOcclusionPipelinePass& operator=(ScreenSpaceAmbientOcclusionPipelinePass&&) = delete;

			static void Register();

		private:
			void BuildPipeline();

			NazaraSlot(Nz::UberShader, OnShaderUpdated, m_onShaderUpdated);

			std::shared_ptr<Nz::RenderPipelineLayout> m_renderPipelineLayout;
			std::shared_ptr<Nz::RenderBuffer> m_passDataBuffer;
			std::shared_ptr<Nz::RenderBufferPool> m_viewerBufferPool;
			std::shared_ptr<Nz::RenderPipeline> m_renderPipeline;
			std::shared_ptr<Nz::RenderPipeline> m_nextRenderPipeline;
			std::shared_ptr<Nz::Texture> m_noiseTexture;
			std::string m_passName;
			Nz::AbstractViewer* m_viewer;
			Nz::RenderBufferView m_viewerDataBuffer;
			Nz::UberShader m_shader;
			bool m_rebuildFramePass;
	};
}

#include <ClientLib/Rendering/ScreenSpaceAmbientOcclusionPipelinePass.inl>

#endif // TSOM_CLIENTLIB_RENDERING_SCREENSPACEAMBIENTOCCLUSIONPIPELINEPASS_HPP
