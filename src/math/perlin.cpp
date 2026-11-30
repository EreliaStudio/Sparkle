#include "math/perlin.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <stdexcept>
#include <utility>

namespace spk
{
	float Perlin::_fade(float value, Interpolation interpolation) noexcept
	{
		switch (interpolation)
		{
		case Interpolation::Linear:
			return value;
		case Interpolation::SmoothStep:
			return value * value * (3.0f - 2.0f * value);
		case Interpolation::Quintic:
			return value * value * value * (value * (value * 6.0f - 15.0f) + 10.0f);
		}
		return value;
	}

	float Perlin::_lerp(float from, float to, float alpha) noexcept
	{
		return from + (to - from) * alpha;
	}

	float Perlin::_gradient1D(int hash, float x) noexcept
	{
		return (hash & 1) != 0 ? x : -x;
	}

	float Perlin::_gradient2D(int hash, float x, float y) noexcept
	{
		// Unit gradients uniformly spaced around the circle. No trigonometry at sampling time.
		static constexpr std::array<std::array<float, 2>, 16> Gradients{{{1.000000000f, 0.0f}, {0.923879533f, 0.382683432f}, {0.707106781f, 0.707106781f}, {0.382683432f, 0.923879533f}, {0.0f, 1.000000000f}, {-0.382683432f, 0.923879533f}, {-0.707106781f, 0.707106781f}, {-0.923879533f, 0.382683432f}, {-1.000000000f, 0.0f}, {-0.923879533f, -0.382683432f}, {-0.707106781f, -0.707106781f}, {-0.382683432f, -0.923879533f}, {0.0f, -1.000000000f}, {0.382683432f, -0.923879533f}, {0.707106781f, -0.707106781f}, {0.923879533f, -0.382683432f}}};
		const auto &gradient = Gradients[hash & 15];
		return gradient[0] * x + gradient[1] * y;
	}

	float Perlin::_gradient3D(int hash, float x, float y, float z) noexcept
	{
		// Symmetric unit gradients: signed permutations of (2,1,0) and cube diagonals.
		static constexpr std::array<std::array<float, 3>, 32> Gradients{{{0.0f, -0.894427191f, -0.447213595f}, {0.0f, -0.894427191f, 0.447213595f}, {0.0f, 0.894427191f, -0.447213595f}, {0.0f, 0.894427191f, 0.447213595f}, {0.0f, -0.447213595f, -0.894427191f}, {0.0f, -0.447213595f, 0.894427191f}, {0.0f, 0.447213595f, -0.894427191f}, {0.0f, 0.447213595f, 0.894427191f}, {-0.447213595f, 0.0f, -0.894427191f}, {0.447213595f, 0.0f, -0.894427191f}, {-0.447213595f, 0.0f, 0.894427191f}, {0.447213595f, 0.0f, 0.894427191f}, {-0.894427191f, 0.0f, -0.447213595f}, {0.894427191f, 0.0f, -0.447213595f}, {-0.894427191f, 0.0f, 0.447213595f}, {0.894427191f, 0.0f, 0.447213595f}, {-0.894427191f, -0.447213595f, 0.0f}, {-0.894427191f, 0.447213595f, 0.0f}, {0.894427191f, -0.447213595f, 0.0f}, {0.894427191f, 0.447213595f, 0.0f}, {-0.447213595f, -0.894427191f, 0.0f}, {-0.447213595f, 0.894427191f, 0.0f}, {0.447213595f, -0.894427191f, 0.0f}, {0.447213595f, 0.894427191f, 0.0f}, {-0.577350269f, -0.577350269f, -0.577350269f}, {-0.577350269f, -0.577350269f, 0.577350269f}, {-0.577350269f, 0.577350269f, -0.577350269f}, {-0.577350269f, 0.577350269f, 0.577350269f}, {0.577350269f, -0.577350269f, -0.577350269f}, {0.577350269f, -0.577350269f, 0.577350269f}, {0.577350269f, 0.577350269f, -0.577350269f}, {0.577350269f, 0.577350269f, 0.577350269f}}};
		const auto &gradient = Gradients[hash & 31];
		return gradient[0] * x + gradient[1] * y + gradient[2] * z;
	}

	int Perlin::_lattice(float coordinate) noexcept
	{
		// At and above 2^31, float spacing is at least 256. Such finite
		// integral coordinates are multiples of the lattice period.
		if (coordinate >= 0x1p31f || coordinate < -0x1p31f)
		{
			return 0;
		}
		return static_cast<int>(static_cast<std::uint32_t>(static_cast<std::int32_t>(coordinate)) & 255u);
	}

	void Perlin::_validateRange(float minimum, float maximum)
	{
		if (!std::isfinite(minimum) || !std::isfinite(maximum) || minimum > maximum)
		{
			throw std::invalid_argument("Perlin sample range must be finite and ordered");
		}
	}

	void Perlin::_reseed(std::uint32_t seed) noexcept
	{
		// Explicit Fisher-Yates and SplitMix64 produce the same permutation
		// across standard library implementations (unlike std::shuffle).
		std::array<int, 256> values{};
		for (std::size_t index = 0; index < values.size(); ++index)
		{
			values[index] = static_cast<int>(index);
		}

		std::uint64_t state = seed;
		const auto next = [&state]() noexcept {
			state += 0x9E3779B97F4A7C15ULL;
			std::uint64_t value = state;
			value = (value ^ (value >> 30)) * 0xBF58476D1CE4E5B9ULL;
			value = (value ^ (value >> 27)) * 0x94D049BB133111EBULL;
			return static_cast<std::uint32_t>((value ^ (value >> 31)) >> 32);
		};

		for (std::size_t count = values.size(); count > 1; --count)
		{
			std::swap(values[count - 1], values[next() % count]);
		}
		for (std::size_t index = 0; index < values.size(); ++index)
		{
			_permutation[index] = values[index];
			_permutation[index + values.size()] = values[index];
		}
		_seed = seed;
	}

	float Perlin::_noise1D(float x) const noexcept
	{
		const float base = std::floor(x);
		const int latticeX = _lattice(base);
		const float dx = x - base;
		const float u = _fade(dx, _interpolation);
		return _lerp(
			_gradient1D(_permutation[latticeX], dx),
			_gradient1D(_permutation[latticeX + 1], dx - 1.0f),
			u);
	}

	float Perlin::_noise2D(float x, float y) const noexcept
	{
		const float baseX = std::floor(x);
		const float baseY = std::floor(y);
		const int ix = _lattice(baseX);
		const int iy = _lattice(baseY);
		const float dx = x - baseX;
		const float dy = y - baseY;
		const float u = _fade(dx, _interpolation);
		const float v = _fade(dy, _interpolation);

		const int aa = _permutation[_permutation[ix] + iy];
		const int ab = _permutation[_permutation[ix] + iy + 1];
		const int ba = _permutation[_permutation[ix + 1] + iy];
		const int bb = _permutation[_permutation[ix + 1] + iy + 1];

		return _lerp(
			_lerp(_gradient2D(aa, dx, dy), _gradient2D(ba, dx - 1.0f, dy), u),
			_lerp(_gradient2D(ab, dx, dy - 1.0f), _gradient2D(bb, dx - 1.0f, dy - 1.0f), u),
			v);
	}

	float Perlin::_noise3D(float x, float y, float z) const noexcept
	{
		const float baseX = std::floor(x);
		const float baseY = std::floor(y);
		const float baseZ = std::floor(z);
		const int ix = _lattice(baseX);
		const int iy = _lattice(baseY);
		const int iz = _lattice(baseZ);
		const float dx = x - baseX;
		const float dy = y - baseY;
		const float dz = z - baseZ;
		const float u = _fade(dx, _interpolation);
		const float v = _fade(dy, _interpolation);
		const float w = _fade(dz, _interpolation);

		const int aaa = _permutation[_permutation[_permutation[ix] + iy] + iz];
		const int aba = _permutation[_permutation[_permutation[ix] + iy + 1] + iz];
		const int aab = _permutation[_permutation[_permutation[ix] + iy] + iz + 1];
		const int abb = _permutation[_permutation[_permutation[ix] + iy + 1] + iz + 1];
		const int baa = _permutation[_permutation[_permutation[ix + 1] + iy] + iz];
		const int bba = _permutation[_permutation[_permutation[ix + 1] + iy + 1] + iz];
		const int bab = _permutation[_permutation[_permutation[ix + 1] + iy] + iz + 1];
		const int bbb = _permutation[_permutation[_permutation[ix + 1] + iy + 1] + iz + 1];

		return _lerp(
			_lerp(
				_lerp(_gradient3D(aaa, dx, dy, dz), _gradient3D(baa, dx - 1.0f, dy, dz), u),
				_lerp(_gradient3D(aba, dx, dy - 1.0f, dz), _gradient3D(bba, dx - 1.0f, dy - 1.0f, dz), u),
				v),
			_lerp(
				_lerp(_gradient3D(aab, dx, dy, dz - 1.0f), _gradient3D(bab, dx - 1.0f, dy, dz - 1.0f), u),
				_lerp(
					_gradient3D(abb, dx, dy - 1.0f, dz - 1.0f),
					_gradient3D(bbb, dx - 1.0f, dy - 1.0f, dz - 1.0f),
					u),
				v),
			w);
	}

	void Perlin::_updateOctaves() noexcept
	{
		double amplitude = 1.0;
		double frequency = _frequency;
		_amplitudeSum = 0.0;
		_validOctaves = 0;
		for (int octave = 0; octave < _octaves; ++octave)
		{
			if (!std::isfinite(amplitude) || !std::isfinite(frequency) || !std::isfinite(_amplitudeSum))
			{
				break;
			}
			_octaveContainer[octave] = {frequency, amplitude};
			_amplitudeSum += amplitude;
			++_validOctaves;
			amplitude *= _persistence;
			frequency *= _lacunarity;
		}
	}

	template <int TDimensions>
	float Perlin::_fractal(float x, float y, float z) const
	{
		const auto sample = [&](const Octave &octave) {
			const auto scale = [&](float coordinate) {
				const double value = static_cast<double>(coordinate) * octave.frequency;
				if (!std::isfinite(value) || std::abs(value) > std::numeric_limits<float>::max())
				{
					throw std::out_of_range("Perlin octave coordinates overflow float range");
				}
				return static_cast<float>(value);
			};
			const float sx = scale(x);
			if constexpr (TDimensions == 1)
			{
				return _noise1D(sx);
			}
			else if constexpr (TDimensions == 2)
			{
				const float sy = scale(y);
				return _noise2D(sx, sy);
			}
			else
			{
				const float sy = scale(y);
				const float sz = scale(z);
				return _noise3D(sx, sy, sz);
			}
		};
		if (_octaves == 1)
		{
			return sample(_octaveContainer[0]);
		}
		double total = 0.0;
		for (int octave = 0; octave < _validOctaves; ++octave)
		{
			const auto &configuration = _octaveContainer[octave];
			total += static_cast<double>(sample(configuration)) * configuration.amplitude;
		}
		if (_validOctaves != _octaves)
		{
			throw std::out_of_range("Perlin fractal parameters overflow");
		}
		return static_cast<float>(total / _amplitudeSum);
	}

	float Perlin::_mapToRange(float value, float minimum, float maximum) noexcept
	{
		const double normalized = std::clamp(static_cast<double>(value) * 0.5 + 0.5, 0.0, 1.0);
		const double mapped = static_cast<double>(minimum) +
							  (static_cast<double>(maximum) - minimum) * normalized;
		return static_cast<float>(std::clamp(mapped, static_cast<double>(minimum), static_cast<double>(maximum)));
	}

	Perlin::Perlin(std::uint32_t seed, Interpolation interpolation)
	{
		setInterpolation(interpolation);
		_reseed(seed);
		_updateOctaves();
	}

	void Perlin::setSeed(std::uint32_t seed) noexcept
	{
		_reseed(seed);
	}

	void Perlin::setInterpolation(Interpolation interpolation)
	{
		if (interpolation != Interpolation::Linear && interpolation != Interpolation::SmoothStep && interpolation != Interpolation::Quintic)
		{
			throw std::invalid_argument("Unknown Perlin interpolation mode");
		}
		_interpolation = interpolation;
	}

	void Perlin::setOctaves(int count)
	{
		if (count < 1 || count > 32)
		{
			throw std::invalid_argument("Perlin octaves must be in [1, 32]");
		}
		_octaves = count;
		_updateOctaves();
	}

	void Perlin::setPersistence(float persistence)
	{
		if (!std::isfinite(persistence) || persistence < 0.0f)
		{
			throw std::invalid_argument("Perlin persistence must be finite and non-negative");
		}
		_persistence = persistence;
		_updateOctaves();
	}

	void Perlin::setLacunarity(float lacunarity)
	{
		if (!std::isfinite(lacunarity) || lacunarity <= 0.0f)
		{
			throw std::invalid_argument("Perlin lacunarity must be finite and positive");
		}
		_lacunarity = lacunarity;
		_updateOctaves();
	}

	void Perlin::setFrequency(float frequency)
	{
		if (!std::isfinite(frequency) || frequency <= 0.0f)
		{
			throw std::invalid_argument("Perlin frequency must be finite and positive");
		}
		_frequency = frequency;
		_updateOctaves();
	}

	std::uint32_t Perlin::seed() const noexcept
	{
		return _seed;
	}

	Perlin::Interpolation Perlin::interpolation() const noexcept
	{
		return _interpolation;
	}

	int Perlin::octaves() const noexcept
	{
		return _octaves;
	}

	float Perlin::persistence() const noexcept
	{
		return _persistence;
	}

	float Perlin::lacunarity() const noexcept
	{
		return _lacunarity;
	}

	float Perlin::frequency() const noexcept
	{
		return _frequency;
	}

	float Perlin::sample1D(float x, float minimum, float maximum) const
	{
		_validateRange(minimum, maximum);
		if (!std::isfinite(x))
		{
			throw std::invalid_argument("Perlin sample coordinates must be finite");
		}
		return _mapToRange(_fractal<1>(x, 0.0f, 0.0f), minimum, maximum);
	}

	float Perlin::sample2D(float x, float y, float minimum, float maximum) const
	{
		_validateRange(minimum, maximum);
		if (!std::isfinite(x) || !std::isfinite(y))
		{
			throw std::invalid_argument("Perlin sample coordinates must be finite");
		}
		return _mapToRange(_fractal<2>(x, y, 0.0f), minimum, maximum);
	}

	float Perlin::sample3D(float x, float y, float z, float minimum, float maximum) const
	{
		_validateRange(minimum, maximum);
		if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z))
		{
			throw std::invalid_argument("Perlin sample coordinates must be finite");
		}
		return _mapToRange(_fractal<3>(x, y, z), minimum, maximum);
	}
}
