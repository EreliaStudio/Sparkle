#include "collision/composite_collider.hpp"

#include "primitive_bounds.hpp"

#include <stdexcept>
#include <type_traits>
#include <utility>

namespace spk
{
	CompositeCollider::CompositeCollider(const std::string &name) :
		Collider(name)
	{
	}

	void CompositeCollider::_validate(const Child &child)
	{
		for (std::size_t column = 0; column < 4; ++column)
		{
			for (std::size_t row = 0; row < 4; ++row)
			{
				if (!std::isfinite(child.localTransform[column][row]))
				{
					throw std::invalid_argument("CompositeCollider requires a finite child transform");
				}
			}
			if (child.localTransform[column][3] != (column == 3 ? 1.0f : 0.0f))
			{
				throw std::invalid_argument("CompositeCollider requires an affine child transform");
			}
		}

		const auto validateShape = [](const auto &shape) {
			if (!PrimitiveBounds::finite(shape.center))
			{
				throw std::invalid_argument("CompositeCollider requires a finite child center");
			}
			using TShape = std::decay_t<decltype(shape)>;
			if constexpr (std::is_same_v<TShape, Box>)
			{
				if (!PrimitiveBounds::finite(shape.size) || shape.size.x < 0 || shape.size.y < 0 || shape.size.z < 0)
				{
					throw std::invalid_argument("CompositeCollider requires finite, nonnegative box size");
				}
			}
			else
			{
				if (!std::isfinite(shape.radius) || shape.radius < 0)
				{
					throw std::invalid_argument("CompositeCollider requires finite, nonnegative radius");
				}
				if constexpr (std::is_same_v<TShape, Capsule>)
				{
					if (!std::isfinite(shape.halfSegmentLength) || shape.halfSegmentLength < 0)
					{
						throw std::invalid_argument("CompositeCollider requires finite, nonnegative half segment length");
					}
				}
			}
		};
		std::visit(validateShape, child.shape);
	}

	Geometry::AxisAlignedBox CompositeCollider::_childBounds(const Child &child, const Matrix4x4 &world)
	{
		const auto computeBounds = [&](const auto &shape) {
			using TShape = std::decay_t<decltype(shape)>;
			if constexpr (std::is_same_v<TShape, Box>)
			{
				return PrimitiveBounds::box(world, shape.center, shape.size);
			}
			else if constexpr (std::is_same_v<TShape, Sphere>)
			{
				return PrimitiveBounds::sphere(world, shape.center, shape.radius);
			}
			else
			{
				return PrimitiveBounds::capsule(world, shape.center, shape.radius, shape.halfSegmentLength);
			}
		};
		return std::visit(computeBounds, child.shape);
	}

	bool CompositeCollider::hasGeometry() const noexcept
	{
		return _enabledCount != 0;
	}

	std::span<const CompositeCollider::Child> CompositeCollider::children() const noexcept
	{
		return _children;
	}

	Matrix4x4 CompositeCollider::childWorldTransform(std::size_t index) const
	{
		const auto &child = _children.at(index);
		return owner() == nullptr ? child.localTransform : owner()->transform().modelMatrix() * child.localTransform;
	}

	Geometry::AxisAlignedBox CompositeCollider::childBoundingBox(std::size_t index) const
	{
		return _childBounds(_children.at(index), childWorldTransform(index));
	}

	Geometry::AxisAlignedBox CompositeCollider::_computeBoundingBox() const
	{
		std::optional<Geometry::AxisAlignedBox> result;
		const auto world = owner() == nullptr ? Matrix4x4::identity() : owner()->transform().modelMatrix();
		for (const auto &child : _children)
		{
			if (child.enabled)
			{
				const auto bounds = _childBounds(child, world * child.localTransform);
				result = result ? result->merged(bounds) : bounds;
			}
		}
		if (!result)
		{
			throw std::logic_error("An empty CompositeCollider has no bounding box");
		}
		return *result;
	}

	std::size_t CompositeCollider::addChild(const Child &child)
	{
		_validate(child);
		_children.push_back(child);
		const auto index = _children.size() - 1;
		_enabledCount += _children.back().enabled ? 1u : 0u;
		_notifyEdition();
		return index;
	}

	void CompositeCollider::setChild(std::size_t index, const Child &child)
	{
		auto &previous = _children.at(index);
		_validate(child);
		if (previous == child)
		{
			return;
		}
		_enabledCount -= previous.enabled ? 1u : 0u;
		previous = child;
		_enabledCount += previous.enabled ? 1u : 0u;
		_notifyEdition();
	}

	void CompositeCollider::removeChild(std::size_t index)
	{
		_enabledCount -= _children.at(index).enabled ? 1u : 0u;
		_children.erase(_children.begin() + static_cast<std::ptrdiff_t>(index));
		_notifyEdition();
	}

	void CompositeCollider::setChildren(std::vector<Child> children)
	{
		std::size_t enabledCount = 0;
		for (const auto &child : children)
		{
			_validate(child);
			enabledCount += child.enabled ? 1u : 0u;
		}
		if (_children == children)
		{
			return;
		}
		_children = std::move(children);
		_enabledCount = enabledCount;
		_notifyEdition();
	}

	void CompositeCollider::clear()
	{
		if (!_children.empty())
		{
			_children.clear();
			_enabledCount = 0;
			_notifyEdition();
		}
	}
}
