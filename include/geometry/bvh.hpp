#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <optional>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <vector>

#include "geometry/axis_aligned_box.hpp"

namespace spk::Geometry
{
	// Dynamic AABB hierarchy. Handles belong to this tree and remain stable
	// until removal. Mutation and traversal require external synchronization.
	template <typename TType>
		requires std::is_nothrow_move_constructible_v<TType> && std::is_nothrow_destructible_v<TType>
	class BVH
	{
	private:
		using Index = std::size_t;
		static constexpr Index InvalidIndex = (std::numeric_limits<Index>::max)();

	public:
		struct Handle
		{
			Index index = InvalidIndex;
			std::uint64_t generation = 0;

			bool operator==(const Handle &) const = default;
		};

	private:
		struct Node
		{
			AxisAlignedBox bounds;
			std::optional<TType> value;
			Index parent = InvalidIndex;
			Index left = InvalidIndex;
			Index right = InvalidIndex;
			std::size_t height = 0;
			std::uint64_t generation = 0;

			[[nodiscard]] bool isLeaf() const noexcept
			{
				return value.has_value();
			}
		};

		std::vector<Node> _nodes;
		Index _root = InvalidIndex;
		Index _free = InvalidIndex;
		std::size_t _size = 0;
		std::uint64_t _generation = 0;

		void _reserveForInsertion()
		{
			// Reserve before changing any links, leaving the tree unchanged
			// if storage allocation fails.
			if (_nodes.capacity() - _nodes.size() >= 2 ||
				(_free != InvalidIndex && _nodes[_free].parent != InvalidIndex))
			{
				return;
			}
			const auto limit = _nodes.max_size();
			if (limit - _nodes.size() < 2)
			{
				throw std::length_error("BVH node capacity exhausted");
			}
			const auto growth = (std::min)(_nodes.capacity(), limit - _nodes.capacity());
			_nodes.reserve((std::max)(_nodes.size() + 2, _nodes.capacity() + growth));
		}

		[[nodiscard]] Index _allocateNode()
		{
			if (_free == InvalidIndex)
			{
				_nodes.emplace_back();
				return _nodes.size() - 1;
			}

			const Index index = _free;
			Node &node = _nodes[index];
			_free = node.parent;
			node.parent = InvalidIndex;
			node.left = InvalidIndex;
			node.right = InvalidIndex;
			node.height = 0;
			node.generation = 0;
			return index;
		}

		void _releaseNode(Index index) noexcept
		{
			Node &node = _nodes[index];
			node.value.reset();
			node.generation = 0;
			node.parent = _free;
			_free = index;
		}

		static void _validateBounds(const AxisAlignedBox &bounds)
		{
			if (!bounds.isValid())
			{
				throw std::invalid_argument("BVH requires finite, ordered bounds");
			}
		}

		[[nodiscard]] Index _requireHandle(Handle handle) const
		{
			if (!contains(handle))
			{
				throw std::invalid_argument("Invalid BVH leaf handle");
			}
			return handle.index;
		}

		void _replaceChild(Index parent, Index oldChild, Index newChild) noexcept
		{
			if (parent == InvalidIndex)
			{
				_root = newChild;
			}
			else if (_nodes[parent].left == oldChild)
			{
				_nodes[parent].left = newChild;
			}
			else
			{
				_nodes[parent].right = newChild;
			}
			_nodes[newChild].parent = parent;
		}

		void _refresh(Index index) noexcept
		{
			Node &node = _nodes[index];
			const Node &left = _nodes[node.left];
			const Node &right = _nodes[node.right];
			node.bounds = left.bounds.merged(right.bounds);
			node.height = 1 + (std::max)(left.height, right.height);
		}

		// Children are unordered: promote the heavy child and leave its
		// taller subtree with it. Leaf indices never change.
		[[nodiscard]] Index _rotate(Index index, Index heavy, Index light) noexcept
		{
			const Index parent = _nodes[index].parent;
			const Index first = _nodes[heavy].left;
			const Index second = _nodes[heavy].right;
			const bool firstTaller = _nodes[first].height > _nodes[second].height;
			const Index kept = firstTaller ? first : second;
			const Index moved = firstTaller ? second : first;

			_replaceChild(parent, index, heavy);
			_nodes[heavy].left = index;
			_nodes[heavy].right = kept;
			_nodes[index].parent = heavy;
			_nodes[kept].parent = heavy;
			_nodes[index].left = light;
			_nodes[index].right = moved;
			_nodes[light].parent = index;
			_nodes[moved].parent = index;
			_refresh(index);
			_refresh(heavy);
			return heavy;
		}

		void _refit(Index index) noexcept
		{
			while (index != InvalidIndex)
			{
				_refresh(index);
				const Index left = _nodes[index].left;
				const Index right = _nodes[index].right;
				if (_nodes[left].height > _nodes[right].height + 1)
				{
					index = _rotate(index, left, right);
				}
				else if (_nodes[right].height > _nodes[left].height + 1)
				{
					index = _rotate(index, right, left);
				}
				index = _nodes[index].parent;
			}
		}

		void _insertLeaf(Index leaf)
		{
			if (_root == InvalidIndex)
			{
				_root = leaf;
				_nodes[leaf].parent = InvalidIndex;
				return;
			}

			Index sibling = _root;
			const AxisAlignedBox bounds = _nodes[leaf].bounds;
			while (!_nodes[sibling].isLeaf())
			{
				const Index left = _nodes[sibling].left;
				const Index right = _nodes[sibling].right;
				const double leftCost = _nodes[left].bounds.merged(bounds).surfaceArea() - _nodes[left].bounds.surfaceArea();
				const double rightCost = _nodes[right].bounds.merged(bounds).surfaceArea() - _nodes[right].bounds.surfaceArea();
				sibling = leftCost < rightCost || (leftCost == rightCost && _nodes[left].height <= _nodes[right].height) ? left : right;
			}

			const Index oldParent = _nodes[sibling].parent;
			const Index parent = _allocateNode();
			_nodes[parent].left = sibling;
			_nodes[parent].right = leaf;
			_replaceChild(oldParent, sibling, parent);
			_nodes[sibling].parent = parent;
			_nodes[leaf].parent = parent;
			_refit(parent);
		}

		void _detachLeaf(Index leaf) noexcept
		{
			if (leaf == _root)
			{
				_root = InvalidIndex;
				return;
			}

			const Index parent = _nodes[leaf].parent;
			const Index grandparent = _nodes[parent].parent;
			const Index sibling = _nodes[parent].left == leaf ? _nodes[parent].right : _nodes[parent].left;
			_replaceChild(grandparent, parent, sibling);
			_nodes[leaf].parent = InvalidIndex;
			_releaseNode(parent);
			_refit(grandparent);
		}

	public:
		BVH() = default;
		BVH(const BVH &) = delete;
		BVH &operator=(const BVH &) = delete;
		BVH(BVH &&) = delete;
		BVH &operator=(BVH &&) = delete;

		[[nodiscard]] bool empty() const noexcept
		{
			return _size == 0;
		}

		[[nodiscard]] std::size_t size() const noexcept
		{
			return _size;
		}

		[[nodiscard]] std::size_t height() const noexcept
		{
			return empty() ? 0 : _nodes[_root].height;
		}

		[[nodiscard]] bool contains(Handle handle) const noexcept
		{
			return handle.index < _nodes.size() && handle.generation != 0 &&
				   _nodes[handle.index].isLeaf() && _nodes[handle.index].generation == handle.generation;
		}

		[[nodiscard]] const TType &value(Handle handle) const
		{
			return *_nodes[_requireHandle(handle)].value;
		}

		[[nodiscard]] const AxisAlignedBox &bounds(Handle handle) const
		{
			return _nodes[_requireHandle(handle)].bounds;
		}

		[[nodiscard]] Handle insert(const AxisAlignedBox &bounds, TType value)
		{
			_validateBounds(bounds);
			if (_generation == (std::numeric_limits<std::uint64_t>::max)())
			{
				throw std::overflow_error("BVH handle generation exhausted");
			}
			_reserveForInsertion();
			const Index leaf = _allocateNode();
			Node &node = _nodes[leaf];
			node.bounds = bounds;
			node.value.emplace(std::move(value));
			node.generation = ++_generation;
			_insertLeaf(leaf);
			++_size;
			return {leaf, _generation};
		}

		void remove(Handle handle)
		{
			const Index leaf = _requireHandle(handle);
			_detachLeaf(leaf);
			_releaseNode(leaf);
			--_size;
		}

		void update(Handle handle, const AxisAlignedBox &bounds)
		{
			_validateBounds(bounds);
			const Index leaf = _requireHandle(handle);
			if (_nodes[leaf].bounds == bounds)
			{
				return;
			}
			// Detach releases the old parent, which is reused on reinsertion.
			_detachLeaf(leaf);
			_nodes[leaf].bounds = bounds;
			_insertLeaf(leaf);
		}

		// Predicate is called on overlapping leaves only. Return false to
		// stop traversal. Do not mutate the tree from the visitor.
		template <typename TVisitor>
		bool query(const AxisAlignedBox &bounds, TVisitor &&visitor) const
		{
			_validateBounds(bounds);
			Index current = _root;
			Index previous = InvalidIndex;
			while (current != InvalidIndex)
			{
				const Node &node = _nodes[current];
				Index next = node.parent;
				if (previous == node.parent)
				{
					if (node.bounds.overlaps(bounds))
					{
						if (node.isLeaf())
						{
							if (!std::invoke(visitor, *node.value))
							{
								return false;
							}
						}
						else
						{
							next = node.left;
						}
					}
				}
				else if (previous == node.left)
				{
					next = node.right;
				}
				previous = current;
				current = next;
			}
			return true;
		}
	};
}
