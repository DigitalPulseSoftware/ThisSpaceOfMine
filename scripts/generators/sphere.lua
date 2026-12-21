local chunksize = 32

local function sdSphere(pos, radius)
	return pos:GetLength() - radius
end

return {
	PlanetType = "round_planet",
	Properties = {
		BlockType = { Type = "block", Default = "dirt" },
		Offset = { Type = "float3", Default = Vec3(0, 0, 0) },
		Radius = { Type = "float", Default = 50 }
	},
	Generator = function (chunk, parameters)
		local blockType = assert(parameters.BlockType, "missing BlockType property")
		local offset = parameters.Offset
		local radius = assert(parameters.Radius, "missing Radius property")

		local planet = chunk:GetContainer()
		local blockLibrary = planet:GetBlockLibrary()
		local blockCount = chunk:GetBlockCount()

		local torusBlock = blockLibrary:GetBlockIndex(blockType)
		if not torusBlock then
			error("invalid block " .. blockType)
		end

		local chunkIndices = chunk:GetIndices()

		local blockSize = chunk:GetBlockSize()

		-- Check if chunk is affected
		local chunkPos = planet:GetChunkPosition(chunkIndices)
		local dist = sdSphere(chunkPos - offset, radius)

		-- sqrt(2) because we're checking distance between the sphere center and the chunk center
		if dist * math.sqrt(2) > chunksize * blockSize then
			return
		end

		local content
		chunk:LockRead(function (lockedChunk)
			content = lockedChunk:GetContent()
		end)

		local blockLocalIndex = 1
		for z = 0, chunksize - 1 do
			for y = 0, chunksize - 1 do
				for x = 0, chunksize - 1 do
					local blockPos = planet:GetBlockIndices(chunkIndices, Vec3(x, y, z))
					local blockPosScaled = blockPos * blockSize - offset

					local dist = sdSphere(blockPosScaled, radius)
					if dist < 0 then
						content[blockLocalIndex] = torusBlock
					end

					::continue::
					blockLocalIndex = blockLocalIndex + 1
				end
			end
		end

		chunk:LockWrite(function (lockedChunk)
			lockedChunk:Reset(content)
		end)
	end
}
