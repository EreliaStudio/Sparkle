#pragma once

#include <cstddef>
#include <span>
#include <variant>
#include <vector>

#include "collision/collider.hpp"

namespace spk
{
	class CompositeCollider final : public Collider
	{
	public:
		struct Box
		{
			Vector3 center{};
			Vector3 size{1, 1, 1};

			bool operator==(const Box &) const = default;
		};

		struct Sphere
		{
			Vector3 center{};
			float radius = 0.5f;

			bool operator==(const Sphere &) const = default;
		};

		struct Capsule
		{
			Vector3 center{};
			float radius = 0.5f;
			float halfSegmentLength = 0.5f;

			bool operator==(const Capsule &) const = default;
		};

		using Shape = std::variant<Box, Sphere, Capsule>;

		struct Child
		{
			Shape shape{Box{}};
			Matrix4x4 localTransform = Matrix4x4::identity();
			bool enabled = true;

			bool operator==(const Child &) const = default;
		};

	private:
		std::vector<Child> _children;
		std::size_t _enabledCount = 0;

		static void _validate(const Child &child);
		[[nodiscard]] static Geometry::AxisAlignedBox _childBounds(const Child &child, const Matrix4x4 &world);

	protected:
		[[nodiscard]] Geometry::AxisAlignedBox _computeBoundingBox() const override;

	public:
		explicit CompositeCollider(const std::string &name = "Composite collider");

		[[nodiscard]] bool hasGeometry() const noexcept override;
		// Borrowed view; edits can invalidate references and shift indices.
		[[nodiscard]] std::span<const Child> children() const noexcept;
		[[nodiscard]] Matrix4x4 childWorldTransform(std::size_t index) const;
		[[nodiscard]] Geometry::AxisAlignedBox childBoundingBox(std::size_t index) const;

		std::size_t addChild(const Child &child);
		void setChild(std::size_t index, const Child &child);
		void removeChild(std::size_t index);
		void setChildren(std::vector<Child> children);
		void clear();
	};
}
