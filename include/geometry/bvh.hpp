#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "container/named_mask.hpp"
#include "geometry/axis_aligned_box.hpp"
#include "geometry/constants.hpp"
#include "geometry/ray.hpp"

namespace spk::Geometry
{
	// Intrusive dynamic hierarchy. Leaves are externally owned and may
	// belong to at most one BVH. Mutation and traversal require external
	// synchronization; visitors must not mutate the tree.
	class BVH
	{
	private:
		class Branch;
		class BranchPack;

	public:
		class Leaf;

		struct Filter
		{
			std::optional<CategoryMask> layers;
			std::optional<CategoryMask> tags;
			std::optional<CategoryMask> groups;
		};

		class Object
		{
		private:
			friend class BVH;
			friend class Branch;
			friend class Leaf;

			Branch *_parent = nullptr;
			AxisAlignedBox _indexedBounds;
			CategoryMask _layerMask;
			CategoryMask _tagMask;
			CategoryMask _groupMask;
			std::size_t _height = 0;

		protected:
			Object();

		public:
			virtual ~Object() = default;

			Object(const Object &) = delete;
			Object &operator=(const Object &) = delete;
			Object(Object &&) = delete;
			Object &operator=(Object &&) = delete;

			// Live geometry; traversal uses the last indexed snapshot instead.
			[[nodiscard]] virtual const AxisAlignedBox &boundingBox() const = 0;
			[[nodiscard]] const CategoryMask &layerMask() const noexcept;
			[[nodiscard]] const CategoryMask &tagMask() const noexcept;
			[[nodiscard]] const CategoryMask &groupMask() const noexcept;
		};

		class Leaf : public Object
		{
		private:
			friend class BVH;

			BVH *_tree = nullptr;

		protected:
			Leaf() = default;

			[[nodiscard]] virtual CategoryMask getLayerMask() const noexcept = 0;
			[[nodiscard]] virtual CategoryMask getTagMask() const noexcept = 0;
			[[nodiscard]] virtual CategoryMask getGroupMask() const noexcept
			{
				return {};
			}

			// Call after changing the source categories, even when detached.
			void refreshCategoryMasks() noexcept;

			// Call after a geometry edition. Detached leaves need no update.
			void refreshBoundingBox();

			// Release intrusive membership without sampling virtual geometry.
			void detachFromBVH() noexcept;

		public:
			~Leaf() override;
		};

	private:
		class Branch final : public Object
		{
		private:
			friend class BVH;
			friend class Leaf;
			friend class BranchPack;

			Object *_left = nullptr;
			Object *_right = nullptr;
			BranchPack *_pack = nullptr;

		public:
			Branch();
			[[nodiscard]] const AxisAlignedBox &boundingBox() const override;

			void refresh() noexcept;
		};

		class BranchPack
		{
		private:
			static constexpr std::size_t Capacity = ::spk::Geometry::Constants::BVHBranchPackCapacity;
			std::array<Branch, Capacity> _branchContainer;
			std::array<Branch *, Capacity> _availableBranchContainer;
			std::size_t _availableCount = Capacity;

		public:
			BranchPack();

			[[nodiscard]] bool full() const noexcept;
			[[nodiscard]] Branch *obtain() noexcept;
			void release(Branch &branch) noexcept;
		};

		Object *_root = nullptr;
		std::vector<std::unique_ptr<BranchPack>> _branchPackContainer;
		std::vector<BranchPack *> _availableBranchPackContainer;
		std::size_t _size = 0;
		std::uint64_t _revision = 0;

		[[nodiscard]] Branch *_allocateBranch();
		void _releaseBranch(Branch &branch) noexcept;

		static void _validateBounds(const AxisAlignedBox &bounds);
		void _requireMembership(const Leaf &leaf) const;
		void _replaceChild(Branch *parent, Object &oldChild, Object &newChild) noexcept;
		[[nodiscard]] Branch *_rotate(Branch &branch, Branch &heavy, Object &light) noexcept;
		void _refit(Branch *branch) noexcept;
		void _insertLeaf(Leaf &leaf, Branch *branch) noexcept;
		[[nodiscard]] Branch *_detachLeaf(Leaf &leaf) noexcept;
		void _remove(Leaf &leaf) noexcept;
		static void _clearMembership(Object *object) noexcept;

	public:
		BVH();
		~BVH();

		BVH(const BVH &) = delete;
		BVH &operator=(const BVH &) = delete;
		BVH(BVH &&) = delete;
		BVH &operator=(BVH &&) = delete;

		[[nodiscard]] std::uint64_t revision() const noexcept
		{
			return _revision;
		}
		[[nodiscard]] bool empty() const noexcept;
		[[nodiscard]] std::size_t size() const noexcept;
		[[nodiscard]] std::size_t height() const noexcept;
		[[nodiscard]] bool contains(const Leaf &leaf) const noexcept;

		// Insertion samples the leaf's bounding box and category masks once.
		// After changing the box, the leaf must refreshBoundingBox() or
		// the caller must update it before querying the tree.
		// Category changes are refreshed separately by the leaf.
		void insert(Leaf &leaf);
		void remove(Leaf &leaf);
		void update(Leaf &leaf);

		// Visits overlapping leaves using cached bounds, without allocation.
		// Return false from the visitor to terminate traversal.
		template <typename TVisitor>
		bool query(const AxisAlignedBox &bounds, TVisitor &&visitor) const
		{
			return query(bounds, Filter{}, std::forward<TVisitor>(visitor));
		}

		// Each configured filter requires at least one shared bit.
		// All configured dimensions must match the same leaf.
		template <typename TVisitor>
		bool query(const AxisAlignedBox &bounds, const Filter &filter, TVisitor &&visitor) const
		{
			_validateBounds(bounds);
			constexpr std::size_t traversalStackCapacity = ::spk::Geometry::Constants::BVHTraversalStackCapacity;
			const Object *current = _root;
			if (current == nullptr)
			{
				return true;
			}
			if (current->_height > traversalStackCapacity)
			{
				return _queryUsingParents(bounds, filter, visitor);
			}

			std::array<const Object *, traversalStackCapacity> pending;
			std::size_t pendingCount = 0;
			while (true)
			{
				if ((!filter.layers || (current->_layerMask & *filter.layers).any()) &&
					(!filter.tags || (current->_tagMask & *filter.tags).any()) &&
					(!filter.groups || (current->_groupMask & *filter.groups).any()) && current->_indexedBounds.overlaps(bounds))
				{
					if (current->_height != 0)
					{
						const auto *branch = static_cast<const Branch *>(current);
						pending[pendingCount++] = branch->_right;
						current = branch->_left;
						continue;
					}
					if (!std::invoke(visitor, static_cast<const Leaf &>(*current)))
					{
						return false;
					}
				}
				if (pendingCount == 0)
				{
					return true;
				}
				current = pending[--pendingCount];
			}
		}

		// Read-only ray candidates; exact surface intersection is the caller's job.
		template <typename TVisitor>
		bool queryRay(const Ray &ray, const Filter &filter, TVisitor &&visitor) const
		{
			return queryRay(ray, filter, ray.length(), std::forward<TVisitor>(visitor));
		}

		template <typename TVisitor>
		bool queryRay(const Ray &ray, const Filter &filter, const double &maximumDistance, TVisitor &&visitor) const
		{
			const Object *current = _root;
			const Object *previous = nullptr;
			while (current != nullptr)
			{
				const Object *next = current->_parent;
				if (previous == current->_parent)
				{
					if ((!filter.layers || (current->_layerMask & *filter.layers).any()) &&
						(!filter.tags || (current->_tagMask & *filter.tags).any()) &&
						(!filter.groups || (current->_groupMask & *filter.groups).any()) && ray.intersect(current->_indexedBounds, maximumDistance))
					{
						if (current->_height == 0)
						{
							if (!std::invoke(visitor, static_cast<const Leaf &>(*current)))
							{
								return false;
							}
						}
						else
						{
							next = static_cast<const Branch *>(current)->_left;
						}
					}
				}
				else if (current->_height != 0 && previous == static_cast<const Branch *>(current)->_left)
				{
					next = static_cast<const Branch *>(current)->_right;
				}
				previous = current;
				current = next;
			}
			return true;
		}

	private:
		template <typename TVisitor>
		bool _queryUsingParents(const AxisAlignedBox &bounds, const Filter &filter, TVisitor &visitor) const
		{
			const Object *current = _root;
			const Object *previous = nullptr;
			while (current != nullptr)
			{
				const Object *next = current->_parent;
				if (previous == current->_parent)
				{
					if ((!filter.layers || (current->_layerMask & *filter.layers).any()) &&
						(!filter.tags || (current->_tagMask & *filter.tags).any()) &&
						(!filter.groups || (current->_groupMask & *filter.groups).any()) && current->_indexedBounds.overlaps(bounds))
					{
						if (current->_height == 0)
						{
							if (!std::invoke(visitor, static_cast<const Leaf &>(*current)))
							{
								return false;
							}
						}
						else
						{
							next = static_cast<const Branch *>(current)->_left;
						}
					}
				}
				else if (current->_height != 0 && previous == static_cast<const Branch *>(current)->_left)
				{
					next = static_cast<const Branch *>(current)->_right;
				}
				previous = current;
				current = next;
			}
			return true;
		}
	};
}
