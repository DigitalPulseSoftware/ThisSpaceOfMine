return function (config)
	local frameGraph = FrameGraph.new()

	local depthBuffer = frameGraph:AddAttachment("DepthBuffer", { Format = PixelFormat.Depth32F })

	frameGraph:AddPass("Depth Prepass", "Raster", {
		Config = {
			RenderQueues = "ForwardOpaque"
		},
		DepthStencil = {
			Clear = ClearDepth.Viewer,
			Output = depthBuffer
		}
	})

	local forwardOutput = frameGraph:AddAttachment("ForwardOutput", { Format = PixelFormat.RGBA16F })

	frameGraph:AddPass("Forward Pass", "Raster", {
		Config = {
			RenderQueues = "ForwardOpaque + ForwardTransparent"
		},
		DepthStencil = {
			Clear = ClearDepth.Viewer,
			Input = depthBuffer,
			Output = depthBuffer
		},
		Outputs = {
			Output0 = {
				Attachment = forwardOutput,
				Clear = ClearColor.Viewer
			}
		},
		Flags = FramePipelinePassFlags.LightShadowing
	})

	local atmosphereOutput = frameGraph:AddAttachment("AtmosphereOutput", { Format = PixelFormat.RGBA16F })
	
	frameGraph:AddPass("Atmosphere Pass", "TSOM_AtmosphereScattering", {
		Inputs = {
			Color = forwardOutput,
			Depth = depthBuffer
		},
		Outputs = {
			Output = atmosphereOutput
		}
	})

	local previousAttachment = atmosphereOutput

	if config.Bloom then
		local bloomLevelCount = 4
		local bloomAttachments = {}

		-- Downscale attachments
		for i = 1, bloomLevelCount do
			local factor = 1 << i
			local attachment = frameGraph:AddAttachment("Bloom_" .. factor, { Format = PixelFormat.RGBA16F, Width = 100000 // factor, Height = 100000 // factor })

			frameGraph:AddPass("Bloom downscale 1/" .. factor, "PostProcess", { 
				Config = {
					Shader = "TSOM.PostProcess.BloomDownscale"
				},
				Inputs = {
					Input0 = previousAttachment
				},
				Outputs = {
					Output0 = attachment
				}
			})

			table.insert(bloomAttachments, attachment)

			previousAttachment = attachment
		end

		-- Upscale attachments
		previousAttachment = table.remove(bloomAttachments)
		for i = bloomLevelCount - 1, 1, -1 do
			local factor = 1 << i
			local attachment = frameGraph:AddAttachmentProxy("Bloom *" .. factor, bloomAttachments[i])

			frameGraph:AddPass("Bloom upscale 1/" .. factor, "PostProcess", { 
				Config = {
					Shader = "TSOM.PostProcess.BloomUpscale"
				},
				Inputs = {
					Input0 = previousAttachment
				},
				Outputs = {
					Output0 = attachment
				}
			})
			previousAttachment = attachment
		end

		local bloomOutput = frameGraph:AddAttachment("BloomOutput", { Format = PixelFormat.RGBA16F })

		frameGraph:AddPass("Bloom merge", "PostProcess", {
			Config = {
				InputCount = 2,
				Shader = "TSOM.PostProcess.BloomMerge"
			},
			Inputs = {
				Input0 = atmosphereOutput,
				Input1 = previousAttachment
			},
			Outputs = {
				Output0 = bloomOutput
			}
		})

		previousAttachment = bloomOutput
	end

	if config.SSAO then
		-- Still WIP
		local ssaoOutput = frameGraph:AddAttachment("SSAO output", { Format = PixelFormat.RGBA8 })

		frameGraph:AddPass("SSAO", "TSOM_SSAO", {
			Inputs = {
				Color = previousAttachment,
				Depth = depthBuffer
			},
			Outputs = {
				Output = ssaoOutput
			}
		})
		previousAttachment = ssaoOutput
	end

	-- Tone mapping
	local toneMappingOutput = frameGraph:AddAttachment("Tone mapping output", { Format = PixelFormat.RGBA8 })

	frameGraph:AddPass("Tone mapping", "PostProcess", { 
		Config = {
			Shader = "TSOM.ToneMapping"
		},
		Inputs = {
			Input0 = previousAttachment
		},
		Outputs = {
			Output0 = toneMappingOutput
		}
	})
	previousAttachment = toneMappingOutput

	-- Debug Draw
	local debugDrawOutput = frameGraph:AddAttachmentProxy("Debug draw output", previousAttachment)
	local debugDrawDepth = frameGraph:AddAttachmentProxy("Debug draw depth output", depthBuffer)

	frameGraph:AddPass("Debug draw", "DebugDraw", {
		Inputs = {
			Input = previousAttachment
		},
		Outputs = {
			Output = debugDrawOutput
		},
		DepthStencil = {
			Input = depthBuffer,
			Output = debugDrawDepth
		},
	})

	previousAttachment = debugDrawOutput
	depthBuffer = debugDrawDepth

	-- ImGui
	if config.ImGui then
		local imguiOutput = frameGraph:AddAttachmentProxy("ImGui output", previousAttachment)

		frameGraph:AddPass("ImGui", "ImGui", {
			Inputs = {
				Input = previousAttachment
			},
			Outputs = {
				Output = imguiOutput
			}
		})

		previousAttachment = imguiOutput
	end

	frameGraph:SetFinalOutput(previousAttachment)
	return frameGraph
end
