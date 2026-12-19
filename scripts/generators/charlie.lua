-- Do not touch to this 2 variables
local perlin = PerlinNoise()
local riverPerlin = PerlinNoise()
local terrainVariationPerlin = PerlinNoise()
local spikePerlin = PerlinNoise()
local chunksize = 32

local function GetBlockIndices(chunkIndices, blockIndices)
	local x = chunkIndices.x * chunksize + blockIndices.x - chunksize * 0.5
	local y = chunkIndices.y * chunksize + blockIndices.z - chunksize * 0.5
	local z = chunkIndices.z * chunksize + blockIndices.y - chunksize * 0.5
	return Vec3(x, y, z)
end

return {
	PlanetType = "round_planet",
	Properties = {
		Radius = { Type = "float", Default = 50 },
		Seed = { Type = "integer", Default = 0 }
	},
	Generator = function (chunk, properties)
		local radius = assert(properties.Radius, "missing Radius property")
		local seed = assert(properties.Seed, "missing Seed property")

		math.randomseed(seed)

		perlin:reseed(math.random(0, 0xFFFFFFFF))
		riverPerlin:reseed(math.random(0, 0xFFFFFFFF))
		terrainVariationPerlin:reseed(math.random(0, 0xFFFFFFFF))
		spikePerlin:reseed(math.random(0, 0xFFFFFFFF))

		local planet = chunk:GetContainer()
		local blockLibrary = planet:GetBlockLibrary()

		local blockSize = chunk:GetBlockSize()

		local emptyBlock = blockLibrary:GetBlockIndex("empty")
		local lavaBlock = blockLibrary:GetBlockIndex("lava")
		local lavaRockBlock = blockLibrary:GetBlockIndex("lava_rocks")
		local snowBlock = blockLibrary:GetBlockIndex("snow")
		local volcanicRock = blockLibrary:GetBlockIndex("volcanic_rock")
		local waterBlock = blockLibrary:GetBlockIndex("water")
		local iceBlock = blockLibrary:GetBlockIndex("ice")

		local chunkIndices = chunk:GetIndices()

		local content = table.new(chunksize * chunksize * chunksize, 0)

		local mountainNoiseScale = 10
		local coreRadius = radius * 0.25
		local hotRadius = radius * 0.4
		local heightMultiplier = radius / 6

		for z = 0, chunksize - 1 do
			for y = 0, chunksize - 1 do
				for x = 0, chunksize - 1 do
					local blockPos = GetBlockIndices(chunkIndices, Vec3(x, y, z))
					local blockPosScaled = blockPos * blockSize-- + posOffset
					local blockPosNorm, distToCenter = blockPosScaled:GetNormal()

					local dir = blockPosNorm:DotProduct(Vec3.Right)

					local riverVariationScale = 0.02 * math.abs(dir) + 0.01
					local river = riverPerlin:normalizedOctave3D_01(blockPos.x * riverVariationScale, blockPos.y * riverVariationScale, blockPos.z * riverVariationScale, 4, 0.1)

					local block = emptyBlock
					if math.abs(dir) > 0.1 then
						local targetBlock
						local heightVariationScale = 5 + dir * 5
						local height = perlin:normalizedOctave3D_01(blockPosNorm.x * heightVariationScale, blockPosNorm.y * heightVariationScale, blockPosNorm.z * heightVariationScale, 4, 0.1)
						if dir > 0 then
							height = height * height
						end
						height = height * heightMultiplier

						local hasSpike
						if dir > 0 then
							local spikeScale = 5
							local spike = spikePerlin:normalizedOctave3D_01(blockPosNorm.x * spikeScale, blockPosNorm.y * spikeScale, blockPosNorm.z * spikeScale, 4, 0.1)

							hasSpike = spike > 0.6
							if hasSpike then
								height = math.pow(height, 0.75 + spike)
							end
						else
							local spikeScale = 8
							local spike = spikePerlin:normalizedOctave3D_01(blockPosNorm.x * spikeScale, blockPosNorm.y * spikeScale, blockPosNorm.z * spikeScale, 4, 0.1)

							hasSpike = spike > 0.75
							if hasSpike then
								height = height + spike * heightMultiplier
							end
						end

						local variationScale = 5
						local variation = terrainVariationPerlin:normalizedOctave3D_01(blockPosNorm.x * variationScale, blockPosNorm.y * variationScale, blockPosNorm.z * variationScale, 4, 0.1)
						
						if dir > 0 then
							if variation > 0.7 and not hasSpike then
								targetBlock = lavaRockBlock
								height = height / 2
							else
								targetBlock = volcanicRock
							end
						else
							if distToCenter > hotRadius then
								targetBlock = hasSpike and iceBlock or snowBlock
							else
								targetBlock = volcanicRock
							end
						end

						if distToCenter <= radius + height then
							block = targetBlock
							if river > 0.45 and river < 0.55 then
								if distToCenter <= radius then
									if dir > 0 or radius < hotRadius then
										if radius >= hotRadius then
											local variationScale = 20
											local variation = terrainVariationPerlin:normalizedOctave3D(blockPosNorm.x * variationScale, blockPosNorm.y * variationScale, blockPosNorm.z * variationScale, 4, 0.1)

											if variation > 0.5 then
												block = lavaRockBlock
											elseif variation < -0.5 then
												block = volcanicRock
											else
												block = lavaBlock
											end
										else
											block = lavaBlock
										end
									elseif distToCenter > radius * 0.9 then
										block = iceBlock
									else
										block = waterBlock
									end
								elseif river > 0.4 and river < 0.6 and not hasSpike then
									block = emptyBlock
								end
							end
						end
					else
						if river > 0.45 and river < 0.55 then
							if distToCenter <= coreRadius * 2 then
								block = volcanicRock
							end
						end
					end

					if distToCenter <= coreRadius then
						block = lavaBlock
					end

					table.insert(content, block)
					::continue::
				end
			end
		end

		chunk:LockWrite(function (lockedChunk)
			lockedChunk:Reset(content)
		end)
	end
}
