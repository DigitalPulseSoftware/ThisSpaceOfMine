// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#include <ClientLib/Rendering/ScreenSpaceAmbientOcclusionPipelinePass.hpp>
#include <CommonLib/AtmosphereScattering.hpp>
#include <Nazara/Core/Components/NodeComponent.hpp>
#include <Nazara/Graphics/AbstractViewer.hpp>
#include <Nazara/Graphics/FrameGraph.hpp>
#include <Nazara/Graphics/FramePipelinePassRegistry.hpp>
#include <Nazara/Graphics/Graphics.hpp>
#include <Nazara/Graphics/RenderBufferPool.hpp>
#include <Nazara/Graphics/ViewerInstance.hpp>
#include <NZSL/Math/FieldOffsets.hpp>
#include <random>

namespace tsom
{
	namespace
	{
		constexpr std::size_t SSAOKernelSize = 64;

		struct ScreenSpaceAmbientOcclusionPassData
		{
			std::size_t kernelSize;
			std::size_t radius;
			std::size_t bias;
			std::size_t samples;

			std::size_t totalSize;

			static constexpr ScreenSpaceAmbientOcclusionPassData Build()
			{
				nzsl::FieldOffsets fieldOffsets(nzsl::StructLayout::Std140);

				ScreenSpaceAmbientOcclusionPassData ssaoPassData;
				ssaoPassData.kernelSize = fieldOffsets.AddField(nzsl::StructFieldType::UInt1);
				ssaoPassData.bias = fieldOffsets.AddField(nzsl::StructFieldType::Float1);
				ssaoPassData.radius = fieldOffsets.AddField(nzsl::StructFieldType::Float1);
				ssaoPassData.samples = fieldOffsets.AddFieldArray(nzsl::StructFieldType::Float3, SSAOKernelSize);

				ssaoPassData.totalSize = fieldOffsets.GetAlignedSize();

				return ssaoPassData;
			}
		};

		struct ScreenSpaceAmbientOcclusionViewerData
		{
			std::size_t invProjMatrix;
			std::size_t viewMatrix;
			std::size_t projectionMatrix;
			std::size_t renderTargetSize;

			std::size_t totalSize;

			static constexpr ScreenSpaceAmbientOcclusionViewerData Build()
			{
				nzsl::FieldOffsets fieldOffsets(nzsl::StructLayout::Std140);

				ScreenSpaceAmbientOcclusionViewerData viewerData;
				viewerData.invProjMatrix = fieldOffsets.AddMatrix(nzsl::StructFieldType::Float1, 4, 4, true);
				viewerData.projectionMatrix = fieldOffsets.AddMatrix(nzsl::StructFieldType::Float1, 4, 4, true);
				viewerData.viewMatrix = fieldOffsets.AddMatrix(nzsl::StructFieldType::Float1, 4, 4, true);
				viewerData.renderTargetSize = fieldOffsets.AddField(nzsl::StructFieldType::Float2);

				viewerData.totalSize = fieldOffsets.GetAlignedSize();

				return viewerData;
			}
		};

		constexpr ScreenSpaceAmbientOcclusionPassData ScreenSpaceAmbientOcclusionPassFields = ScreenSpaceAmbientOcclusionPassData::Build();
		constexpr ScreenSpaceAmbientOcclusionViewerData ScreenSpaceAmbientOcclusionViewerFields = ScreenSpaceAmbientOcclusionViewerData::Build();
	}

	ScreenSpaceAmbientOcclusionPipelinePass::ScreenSpaceAmbientOcclusionPipelinePass(PassData& passData, std::string passName, const Nz::ParameterList& parameterList) :
	FramePipelinePass({}),
	m_passName(std::move(passName)),
	m_viewer(passData.viewer),
	m_shader(nzsl::ShaderStageType::Fragment | nzsl::ShaderStageType::Vertex, "TSOM.SSAO")
	{
		std::shared_ptr<Nz::RenderDevice> renderDevice = Nz::Graphics::Instance()->GetRenderDevice();

		std::array<Nz::UInt8, ScreenSpaceAmbientOcclusionPassFields.totalSize> passDataBuffer;
		Nz::AccessByOffset<Nz::UInt32&>(&passDataBuffer[0], ScreenSpaceAmbientOcclusionPassFields.kernelSize) = 64;
		Nz::AccessByOffset<float&>(&passDataBuffer[0], ScreenSpaceAmbientOcclusionPassFields.bias) = 0.025f;
		Nz::AccessByOffset<float&>(&passDataBuffer[0], ScreenSpaceAmbientOcclusionPassFields.radius) = 0.5f;
		Nz::SparsePtr<Nz::Vector3f> kernelSamples(Nz::AccessByOffset<Nz::Vector3f*>(&passDataBuffer[0], ScreenSpaceAmbientOcclusionPassFields.samples), 16);

		std::uniform_real_distribution<float> random0Pos1(0.0, 1.0);
		std::uniform_real_distribution<float> randomNeg1Pos1(-1.0, 1.0);
		std::default_random_engine generator;
		for (unsigned int i = 0; i < SSAOKernelSize; ++i)
		{
			Nz::Vector3f sample(
				randomNeg1Pos1(generator),
				randomNeg1Pos1(generator),
				random0Pos1(generator)
			);
			sample = Nz::Vector3f::Normalize(sample);
			sample *= random0Pos1(generator);

			float scale = float(i) / SSAOKernelSize;
			scale = Nz::Lerp(0.1f, 1.0f, scale * scale);

			kernelSamples[i] = sample * scale;
		}

		m_passDataBuffer = renderDevice->InstantiateBuffer(ScreenSpaceAmbientOcclusionPassFields.totalSize, Nz::BufferUsage::DeviceLocal | Nz::BufferUsage::UniformBuffer, passDataBuffer.data());

		Nz::TextureInfo noiseTextureInfo;
		noiseTextureInfo.type = Nz::ImageType::E2D;
		noiseTextureInfo.width = 4;
		noiseTextureInfo.height = 4;
		noiseTextureInfo.pixelFormat = Nz::PixelFormat::RG32F;
		noiseTextureInfo.usageFlags = Nz::TextureUsage::ShaderSampling | Nz::TextureUsage::TransferDestination;

		std::array<Nz::Vector2f, 4 * 4> noiseTextureData;
		for (Nz::Vector2f& noise : noiseTextureData)
			noise = Nz::Vector2f(randomNeg1Pos1(generator), randomNeg1Pos1(generator)); // rotate around z-axis (in tangent space)

		m_noiseTexture = renderDevice->InstantiateTexture(noiseTextureInfo, &noiseTextureData[0], false);

		m_viewerBufferPool = std::make_shared<Nz::RenderBufferPool>(renderDevice, Nz::BufferUsage::UniformBuffer, ScreenSpaceAmbientOcclusionViewerFields.totalSize, 32);

		Nz::RenderPipelineLayoutInfo layoutInfo;
		layoutInfo.bindings.assign({
			// Pass data
			{
				0, 0, 1,
				Nz::ShaderBindingType::UniformBuffer,
				nzsl::ShaderStageType::Fragment
			},
			// Viewer data
			{
				0, 1, 1,
				Nz::ShaderBindingType::UniformBuffer,
				nzsl::ShaderStageType::Fragment
			},
			// Noise texture
			{
				0, 2, 1,
				Nz::ShaderBindingType::Sampler,
				nzsl::ShaderStageType::Fragment
			},
			// Color texture
			{
				0, 3, 1,
				Nz::ShaderBindingType::Sampler,
				nzsl::ShaderStageType::Fragment
			},
			// Normal texture
			{
				0, 4, 1,
				Nz::ShaderBindingType::Sampler,
				nzsl::ShaderStageType::Fragment
			},
			// Depth texture
			{
				0, 5, 1,
				Nz::ShaderBindingType::Sampler,
				nzsl::ShaderStageType::Fragment
			}
		});

		m_renderPipelineLayout = renderDevice->InstantiateRenderPipelineLayout(std::move(layoutInfo));
		if (!m_renderPipelineLayout)
			throw std::runtime_error("failed to instantiate SSAO postprocess RenderPipelineLayout");

		m_onShaderUpdated.Connect(m_shader.OnShaderUpdated, [this](Nz::UberShader*)
		{
			BuildPipeline();
		});
		BuildPipeline();
	}

	void ScreenSpaceAmbientOcclusionPipelinePass::Prepare(FrameData& frameData)
	{
		if (m_nextRenderPipeline)
		{
			if (m_renderPipeline)
				frameData.renderResources.PushForRelease(std::move(m_renderPipeline));

			m_renderPipeline = std::move(m_nextRenderPipeline);
			m_rebuildFramePass = true;
		}

		//TODO(?): update UBO only when camera moves?
		std::size_t bufferIndex;
		auto [renderBuffer, renderBufferView] = m_viewerBufferPool->Allocate(bufferIndex);

		auto& viewerInstance = m_viewer->GetViewerInstance();

		auto& allocation = frameData.renderResources.GetUploadPool().Allocate(ScreenSpaceAmbientOcclusionViewerFields.totalSize);
		Nz::AccessByOffset<Nz::Matrix4f&>(allocation.mappedPtr, ScreenSpaceAmbientOcclusionViewerFields.invProjMatrix) = viewerInstance.GetInvProjectionMatrix();
		Nz::AccessByOffset<Nz::Matrix4f&>(allocation.mappedPtr, ScreenSpaceAmbientOcclusionViewerFields.viewMatrix) = viewerInstance.GetViewMatrix();
		Nz::AccessByOffset<Nz::Matrix4f&>(allocation.mappedPtr, ScreenSpaceAmbientOcclusionViewerFields.projectionMatrix) = viewerInstance.GetProjectionMatrix();
		Nz::AccessByOffset<Nz::Vector2f&>(allocation.mappedPtr, ScreenSpaceAmbientOcclusionViewerFields.renderTargetSize) = viewerInstance.GetTargetSize();

		frameData.renderResources.Execute([&](Nz::CommandBufferBuilder& builder)
		{
			builder.CopyBuffer(allocation, renderBufferView);
			builder.MemoryBarrier({ .srcStageMask = Nz::PipelineStage::Transfer, .dstStageMask = Nz::PipelineStage::FragmentShader, .srcAccessMask = Nz::MemoryAccess::TransferWrite, .dstAccessMask = Nz::MemoryAccess::UniformBufferRead });
		}, Nz::QueueType::Transfer);

		frameData.renderResources.PushReleaseCallback([pool = m_viewerBufferPool, bufferIndex]
		{
			pool->Free(bufferIndex);
		});

		m_viewerDataBuffer = renderBufferView;
	}

	Nz::FramePass& ScreenSpaceAmbientOcclusionPipelinePass::RegisterToFrameGraph(Nz::FrameGraph& frameGraph, const PassInputOuputs& inputOuputs)
	{
		if (inputOuputs.inputAttachments.size() != 3)
			throw std::runtime_error("two inputs expected");

		if (inputOuputs.outputAttachments.size() != 1)
			throw std::runtime_error("one output expected");

		if (inputOuputs.depthStencilInput != InvalidAttachmentIndex)
			throw std::runtime_error("unexpected depth-stencil output");

		if (inputOuputs.depthStencilOutput != InvalidAttachmentIndex)
			throw std::runtime_error("unexpected depth-stencil output");

		std::size_t inputColorBufferIndex = inputOuputs.inputAttachments[0].attachmentIndex;
		std::size_t inputNormalBufferIndex = inputOuputs.inputAttachments[1].attachmentIndex;
		std::size_t inputDepthBufferIndex = inputOuputs.inputAttachments[2].attachmentIndex;

		Nz::FramePass& postProcess = frameGraph.AddPass(m_passName);
		postProcess.AddInput(inputColorBufferIndex);
		postProcess.AddInput(inputNormalBufferIndex);
		postProcess.AddInput(inputDepthBufferIndex);
		postProcess.SetInputAccess(2, Nz::TextureLayout::DepthStencilReadOnly, Nz::PipelineStage::FragmentShader, Nz::MemoryAccess::ShaderRead);

		postProcess.AddOutput(inputOuputs.outputAttachments[0].attachmentIndex);

		postProcess.SetExecutionCallback([&]
		{
			return Nz::FramePassExecution::UpdateAndExecute;
		});

		auto& samplerCache = Nz::Graphics::Instance()->GetSamplerCache();
		const auto& sampler = samplerCache.Get({});
		const auto& noiseSampler = samplerCache.Get({ .magFilter = Nz::SamplerFilter::Nearest, .minFilter = Nz::SamplerFilter::Nearest, .wrapModeU = Nz::SamplerWrap::Repeat, .wrapModeV = Nz::SamplerWrap::Repeat });

		postProcess.SetCommandCallback([this, inputColorBufferIndex, inputNormalBufferIndex, inputDepthBufferIndex, sampler, noiseSampler](Nz::CommandBufferBuilder& builder, const Nz::FramePassEnvironment& env)
		{
			const auto& colorTexture = env.frameGraph.GetAttachmentTexture(inputColorBufferIndex);
			const auto& normalTexture = env.frameGraph.GetAttachmentTexture(inputNormalBufferIndex);
			const auto& depthTexture = env.frameGraph.GetAttachmentTexture(inputDepthBufferIndex);

			Nz::ShaderBindingPtr shaderBinding = m_renderPipelineLayout->AllocateShaderBinding(0);
			shaderBinding->Update({
				{
					0,
					Nz::ShaderBinding::UniformBufferBinding {
						m_passDataBuffer.get(), 0, m_passDataBuffer->GetSize()
					}
				},
				{
					1,
					Nz::ShaderBinding::UniformBufferBinding {
						m_viewerDataBuffer.GetBuffer(), m_viewerDataBuffer.GetOffset(), m_viewerDataBuffer.GetSize()
					}
				},
				{
					2,
					Nz::ShaderBinding::SampledTextureBinding {
						m_noiseTexture.get(), noiseSampler.get()
					}
				},
				{
					3,
					Nz::ShaderBinding::SampledTextureBinding {
						colorTexture.get(), sampler.get()
					}
				},
				{
					4,
					Nz::ShaderBinding::SampledTextureBinding {
						normalTexture.get(), sampler.get()
					}
				},
				{
					5,
					Nz::ShaderBinding::SampledTextureBinding {
						depthTexture.get(), sampler.get(), Nz::TextureLayout::DepthStencilReadOnly
					}
				}
			});

			builder.SetScissor(env.renderRect);
			builder.SetViewport(env.renderRect);

			builder.BindRenderPipeline(*m_renderPipeline);
			builder.BindRenderShaderBinding(0, *shaderBinding);

			builder.Draw(3);

			if (shaderBinding)
				env.renderResources.PushForRelease(std::move(shaderBinding));

			m_rebuildFramePass = false;
		});

		return postProcess;
	}

	void ScreenSpaceAmbientOcclusionPipelinePass::Register()
	{
		Nz::FramePipelinePassRegistry& passRegistry = Nz::Graphics::Instance()->GetFramePipelinePassRegistry();
		passRegistry.RegisterPass<ScreenSpaceAmbientOcclusionPipelinePass>("TSOM_SSAO", { "Color", "Normal", "Depth" }, { "Output" });
	}

	void ScreenSpaceAmbientOcclusionPipelinePass::BuildPipeline()
	{
		std::shared_ptr<Nz::RenderDevice> renderDevice = Nz::Graphics::Instance()->GetRenderDevice();

		Nz::RenderPipelineInfo pipelineInfo;
		pipelineInfo.pipelineLayout = m_renderPipelineLayout;
		pipelineInfo.shaderModules.push_back(m_shader.Get({}));

		m_nextRenderPipeline = renderDevice->InstantiateRenderPipeline(pipelineInfo);
	}
}
