local chunksize = 32

local clamp = math.clamp
local max = math.max
local min = math.min

local function sdCone(pos, radius, halfHeight)
	local p = Vec2(Vec2(pos.x, pos.z):GetLength() - radius, pos.y + halfHeight)
	local e = Vec2(-radius, 2.0 * halfHeight)
	local q = p - e * clamp(p:DotProduct(e) / e:DotProduct(e), 0.0, 1.0)
	local d = q:GetLength()

	return max(q.x, q.y) > 0.0 and d or -min(d, p.y)
end

--[[
float cone(vec3 position, float radius, float halfHeight) {
    vec2 p = vec2(length(position.xz) - radius, position.y + halfHeight);
    vec2 e = vec2(-radius, 2.0 * halfHeight);
    vec2 q = p - e * clamp(dot(p, e) / dot(e, e), 0.0, 1.0);
    float d = length(q);
    return max(q.x, q.y) > 0.0 ? d : -min(d, p.y);
}
]]

return {
	PlanetType = "round_planet",
	Properties = {
		BlockType = { Type = "block", Default = "dirt" },
		HalfHeight = { Type = "float", Default = 10 },
		Offset = { Type = "float3", Default = Vec3(0, 0, 0) },
		Radius = { Type = "float", Default = 50 }
	},
	Generator = function (chunk, parameters)
		local blockType = assert(parameters.BlockType, "missing BlockType property")
		local halfHeight = assert(parameters.HalfHeight, "missing HalfHeight property")
		local offset = assert(parameters.Offset, "missing Offset property")
		local radius = assert(parameters.Radius, "missing Radius property")

		local planet = chunk:GetContainer()
		local blockLibrary = planet:GetBlockLibrary()

		local targetBlock = blockLibrary:GetBlockIndex(blockType)
		if not targetBlock then
			error("invalid block " .. blockType)
		end

		local chunkIndices = chunk:GetIndices()

		local blockSize = chunk:GetBlockSize()

		-- Check if chunk is affected
		local chunkPos = planet:GetChunkPosition(chunkIndices)
		local dist = sdCone(chunkPos - offset, radius, halfHeight)

		if dist * 0.5 > chunksize * blockSize then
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

					local dist = sdCone(blockPosScaled, radius, halfHeight)
					if dist < 0 then
						content[blockLocalIndex] = targetBlock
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
