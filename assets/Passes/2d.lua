return function (config)
	local frameGraph = FrameGraph.new()

	local depthBuffer = frameGraph:AddAttachment("DepthBuffer", { Format = PixelFormat.Depth32F })
	local forwardOutput = frameGraph:AddAttachment("ForwardOutput", { Format = PixelFormat.RGBA8 })

	frameGraph:AddPass("UI Pass", "Raster", {
		Config = {
			RenderQueues = "UI"
		},
		DepthStencil = {
			Clear = ClearDepth.Viewer,
			Output = depthBuffer
		},
		Outputs = {
			Output0 = {
				Attachment = forwardOutput,
				Clear = ClearColor.Viewer
			}
		}
	})
    local previousAttachment = forwardOutput

	-- Tone mapping
	local gammaCorrectionOutput = frameGraph:AddAttachment("Gamma corrected", { Format = PixelFormat.RGBA8 })

	frameGraph:AddPass("Gamma correction", "PostProcess", { 
		Config = {
			Shader = "PostProcess.GammaCorrection"
		},
		Inputs = {
			Input0 = previousAttachment
		},
		Outputs = {
			Output0 = gammaCorrectionOutput
		}
	})
    previousAttachment = gammaCorrectionOutput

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