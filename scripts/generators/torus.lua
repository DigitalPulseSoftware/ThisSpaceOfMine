local perlin = PerlinNoise()
local spikePerlin = PerlinNoise()
local chunksize = 32
local scale = 0.02-- / 4
local freespace = 30

-- https://iquilezles.org/articles/distfunctions/
local function sdTorus(p, t)
	local q = Vec2(Vec2(p.x, p.z):GetLength() - t.x, p.y)
	return q:GetLength() - t.y
end

local function sdSphere(pos, radius)
	return pos:GetLength() - radius
end

local function sdOctahedron(p, s)
	p = Vec3(math.abs(p.x), math.abs(p.y), math.abs(p.z))
	return (p.x+p.y+p.z-s)*0.57735027;
end

--[[
float sdCappedCylinder( vec3 p, float r, float h )
{
  vec2 d = abs(vec2(length(p.xz),p.y)) - vec2(r,h);
  return min(max(d.x,d.y),0.0) + length(max(d,0.0));
}
]]

local function sdCappedCylinder(p, r, h)
  local d = Vec2(Vec2(p.x, p.z):GetLength(), math.abs(p.y)) - Vec2(r, h)
  d.x = math.max(d.x, 0.0)
  d.y = math.max(d.y, 0.0)
  return math.min(math.max(d.x, d.y),0.0) + d:GetLength()
end


return {
	PlanetType = "torus_planet",
	Properties = {
		BlockType = { Type = "block", Default = "dirt" },
		Offset = { Type = "float3", Default = Vec3(0, 0, 0) },
		Radius = { Type = "float", Default = 50 },
		Rotation = { Type = "float2", Default = Vec2(0, 0) },
		Thickness = { Type = "float", Default = 20 }
	},
	Generator = function (chunk, parameters)
		local blockType = assert(parameters.BlockType, "missing BlockType property")
		local radius = assert(parameters.Radius, "missing Radius property")
		local thickness = assert(parameters.Thickness, "missing Thickness property")

		local planet = chunk:GetContainer()
		local blockLibrary = planet:GetBlockLibrary()
		local blockCount = chunk:GetBlockCount()

		local torusBlock = blockLibrary:GetBlockIndex(blockType)
		if not torusBlock then
			error("invalid block " .. blockType)
		end

		local empty = blockLibrary:GetBlockIndex("empty")
		local dirt = blockLibrary:GetBlockIndex("dirt")
		local grass = blockLibrary:GetBlockIndex("grass")
		local snow = blockLibrary:GetBlockIndex("snow")
		local stone = blockLibrary:GetBlockIndex("stone")
		local stoneMossy = blockLibrary:GetBlockIndex("stone_mossy")
		local carbonFiber = blockLibrary:GetBlockIndex("carbon_fiber")

		local chunkIndices = chunk:GetIndices()

		local blockSize = chunk:GetBlockSize()
		local sphereRadius = radius / 8

		--local maxHeight = (Vec3(chunkcount.x, chunkcount.y, chunkcount.z) + Vec3(1)) / 2
		--maxHeight = maxHeight * chunksize

		local rotation = Quaternion.AngleAxis(math.rad(parameters.Rotation.y or 0), Vec3(0, 0, 1)) * Quaternion.AngleAxis(math.rad(parameters.Rotation.x or 0), Vec3(1, 0, 0))
		local offset = parameters.Offset

		-- Check if chunk is affected
		local chunkPos = planet:GetChunkPosition(chunkIndices)
		local dist = sdTorus(rotation * chunkPos + offset, Vec2(radius, thickness))
		if dist > chunksize * blockSize then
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
					local blockPosScaled = blockPos * blockSize-- + posOffset

					--[[local depth = math.min(
						maxHeight.x - math.abs(blockPos.x),
						maxHeight.y - math.abs(blockPos.y),
						maxHeight.z - math.abs(blockPos.z)
					)]]
				--[[local depth = maxHeight.x - math.max(0, sdTorus(blockPos, Vec2(20, 50)))

					if (depth < freespace) then
						table.insert(content, empty)
						goto continue
					end

					depth = depth - freespace
					--depth = depth * 0.25

					local presence = perlin:normalizedOctave3D_01(blockPos.x * scale, blockPos.y * scale, blockPos.z * scale, 4, 0.5)
					if depth < 20 then
						presence = presence * math.max(depth / 20.0, 1.0)
					end

					presence = presence + depth / math.max(maxHeight.x, maxHeight.y, maxHeight.z)

					local blockIndex
					if presence > 0.6 then
						if depth < 6 * 2 then
							blockIndex = snow
						elseif depth <= 18 * 2 then
							blockIndex = dirt
						else
							blockIndex = math.random() > 0.1 and stone or stoneMossy
						end
					else
						blockIndex = empty
					end

					table.insert(content, blockIndex)]]

					local block = empty
					--[[if blockPos.y < thickness * 0.25 and blockPos.y > -thickness * 0.25 and distToCenter < radius * 0.5 then
						local spikeScale = 7
						local spikeBase = spikePerlin:normalizedOctave3D_01(blockPosNorm.x * spikeScale, 0, blockPosNorm.y * spikeScale, 4, 0.1)

						if spikeBase > 0.6 then
							local spike = spikePerlin:normalizedOctave3D_01(blockPosNorm.x * spikeScale, blockPosNorm.z * spikeScale, blockPosNorm.y * spikeScale, 4, 0.1)
							spike = spike - math.abs(blockPos.y) * 0.02
							if spike > 0.55 then
								local heightSphere = math.pow(10, 1 + spikeBase) / 10
								local heightTorus = math.pow(10, 1 + spike) / 2
								if distToCenter < sphereRadius * 0.5 + heightSphere then
									block = carbonFiber
								end
								if distToCenter + heightTorus > radius * 0.5 - thickness * 0.5 then
									block = carbonFiber
								end
							end
						end
					end]]

					blockPosScaled = rotation * blockPosScaled + offset

					local dist = sdTorus(blockPosScaled, Vec2(radius, thickness))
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
