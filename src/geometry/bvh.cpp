#include "geometry/bvh.hpp"

#include <algorithm>
#include <stdexcept>

namespace spk::Geometry
{
	BVH::Object::Object() = default;

	BVH::Branch::Branch() = default;

	BVH::BranchPack::BranchPack()
	{
		for (std::size_t i = 0; i < Capacity; ++i)
		{
			auto &branch = _branchContainer[i];
			branch._pack = this;
			_availableBranchContainer[Capacity - 1 - i] = &branch;
		}
	}

	bool BVH::BranchPack::full() const noexcept
	{
		return _availableCount == 0;
	}

	BVH::Branch *BVH::BranchPack::obtain() noexcept
	{
		return _availableBranchContainer[--_availableCount];
	}

	void BVH::BranchPack::release(Branch &branch) noexcept
	{
		_availableBranchContainer[_availableCount++] = &branch;
	}

	BVH::BVH() = default;

	BVH::Leaf::~Leaf()
	{
		detachFromBVH();
	}

	void BVH::Leaf::detachFromBVH() noexcept
	{
		if (_tree != nullptr)
		{
			_tree->_remove(*this);
		}
	}

	void BVH::Leaf::refreshBoundingBox()
	{
		if (_tree != nullptr)
		{
			_tree->update(*this);
		}
	}

	void BVH::Leaf::refreshCategoryMasks() noexcept
	{
		const auto layers = getLayerMask();
		const auto tags = getTagMask();
		const auto groups = getGroupMask();
		if (_layerMask == layers && _tagMask == tags && _groupMask == groups)
		{
			return;
		}
		_layerMask = layers;
		_tagMask = tags;
		_groupMask = groups;
		if (_tree != nullptr)
		{
			++_tree->_revision;
		}
		for (Branch *parent = _parent; parent != nullptr; parent = parent->_parent)
		{
			const auto nextLayers = parent->_left->_layerMask | parent->_right->_layerMask;
			const auto nextTags = parent->_left->_tagMask | parent->_right->_tagMask;
			const auto nextGroups = parent->_left->_groupMask | parent->_right->_groupMask;
			if (parent->_layerMask == nextLayers && parent->_tagMask == nextTags && parent->_groupMask == nextGroups)
			{
				break;
			}
			parent->_layerMask = nextLayers;
			parent->_tagMask = nextTags;
			parent->_groupMask = nextGroups;
		}
	}

	const CategoryMask &BVH::Object::layerMask() const noexcept
	{
		return _layerMask;
	}

	const CategoryMask &BVH::Object::tagMask() const noexcept
	{
		return _tagMask;
	}

	const CategoryMask &BVH::Object::groupMask() const noexcept
	{
		return _groupMask;
	}

	const AxisAlignedBox &BVH::Branch::boundingBox() const
	{
		return _indexedBounds;
	}

	void BVH::Branch::refresh() noexcept
	{
		_indexedBounds = _left->_indexedBounds.merged(_right->_indexedBounds);
		_layerMask = _left->_layerMask | _right->_layerMask;
		_tagMask = _left->_tagMask | _right->_tagMask;
		_groupMask = _left->_groupMask | _right->_groupMask;
		_height = 1 + (std::max)(_left->_height, _right->_height);
	}

	BVH::~BVH()
	{
		_clearMembership(_root);
	}

	BVH::Branch *BVH::_allocateBranch()
	{
		if (_availableBranchPackContainer.empty())
		{
			// Reserve a slot for every owned pack, so release never allocates.
			if (_availableBranchPackContainer.capacity() <= _branchPackContainer.size())
			{
				_availableBranchPackContainer.reserve(_branchPackContainer.size() * 2 + 1);
			}
			_branchPackContainer.push_back(std::make_unique<BranchPack>());
			_availableBranchPackContainer.push_back(_branchPackContainer.back().get());
		}
		auto *pack = _availableBranchPackContainer.back();
		auto *branch = pack->obtain();
		if (pack->full())
		{
			_availableBranchPackContainer.pop_back();
		}
		return branch;
	}

	void BVH::_releaseBranch(Branch &branch) noexcept
	{
		branch._parent = nullptr;
		branch._left = nullptr;
		branch._right = nullptr;
		branch._height = 0;
		branch._indexedBounds = {};
		branch._layerMask.reset();
		branch._tagMask.reset();
		branch._groupMask.reset();

		auto *pack = branch._pack;
		if (pack->full())
		{
			_availableBranchPackContainer.push_back(pack);
		}
		pack->release(branch);
	}

	void BVH::_validateBounds(const AxisAlignedBox &bounds)
	{
		if (!bounds.isValid())
		{
			throw std::invalid_argument("BVH requires finite, ordered bounds");
		}
	}

	void BVH::_requireMembership(const Leaf &leaf) const
	{
		if (!contains(leaf))
		{
			throw std::invalid_argument("Leaf does not belong to this BVH");
		}
	}

	void BVH::_replaceChild(Branch *parent, Object &oldChild, Object &newChild) noexcept
	{
		if (parent == nullptr)
		{
			_root = &newChild;
		}
		else if (parent->_left == &oldChild)
		{
			parent->_left = &newChild;
		}
		else
		{
			parent->_right = &newChild;
		}
		newChild._parent = parent;
	}

	BVH::Branch *BVH::_rotate(Branch &branch, Branch &heavy, Object &light) noexcept
	{
		Branch *parent = branch._parent;
		const bool leftTaller = heavy._left->_height > heavy._right->_height;
		Object *kept = leftTaller ? heavy._left : heavy._right;
		Object *moved = leftTaller ? heavy._right : heavy._left;

		_replaceChild(parent, branch, heavy);
		heavy._left = &branch;
		heavy._right = kept;
		branch._parent = &heavy;
		kept->_parent = &heavy;
		branch._left = &light;
		branch._right = moved;
		light._parent = &branch;
		moved->_parent = &branch;
		branch.refresh();
		heavy.refresh();
		return &heavy;
	}

	void BVH::_refit(Branch *branch) noexcept
	{
		while (branch != nullptr)
		{
			branch->refresh();
			Object *left = branch->_left;
			Object *right = branch->_right;
			if (left->_height > right->_height + 1)
			{
				branch = _rotate(*branch, static_cast<Branch &>(*left), *right);
			}
			else if (right->_height > left->_height + 1)
			{
				branch = _rotate(*branch, static_cast<Branch &>(*right), *left);
			}
			branch = branch->_parent;
		}
	}

	void BVH::_insertLeaf(Leaf &leaf, Branch *branch) noexcept
	{
		if (_root == nullptr)
		{
			_root = &leaf;
			leaf._parent = nullptr;
			return;
		}

		Object *sibling = _root;
		while (sibling->_height != 0)
		{
			const auto *candidate = static_cast<const Branch *>(sibling);
			Object *left = candidate->_left;
			Object *right = candidate->_right;
			const double leftCost = left->_indexedBounds.merged(leaf._indexedBounds).surfaceArea() - left->_indexedBounds.surfaceArea();
			const double rightCost = right->_indexedBounds.merged(leaf._indexedBounds).surfaceArea() - right->_indexedBounds.surfaceArea();
			sibling = leftCost < rightCost || (leftCost == rightCost && left->_height <= right->_height) ? left : right;
		}

		Branch *oldParent = sibling->_parent;
		branch->_left = sibling;
		branch->_right = &leaf;
		_replaceChild(oldParent, *sibling, *branch);
		sibling->_parent = branch;
		leaf._parent = branch;
		_refit(branch);
	}

	BVH::Branch *BVH::_detachLeaf(Leaf &leaf) noexcept
	{
		if (_root == &leaf)
		{
			_root = nullptr;
			return nullptr;
		}

		Branch *parent = leaf._parent;
		Branch *grandparent = parent->_parent;
		Object *sibling = parent->_left == &leaf ? parent->_right : parent->_left;
		_replaceChild(grandparent, *parent, *sibling);
		leaf._parent = nullptr;
		_refit(grandparent);
		return parent;
	}

	void BVH::_remove(Leaf &leaf) noexcept
	{
		if (auto *branch = _detachLeaf(leaf); branch != nullptr)
		{
			_releaseBranch(*branch);
		}
		leaf._tree = nullptr;
		--_size;
		++_revision;
	}

	void BVH::_clearMembership(Object *object) noexcept
	{
		if (object == nullptr)
		{
			return;
		}
		if (object->_height == 0)
		{
			auto &leaf = static_cast<Leaf &>(*object);
			leaf._tree = nullptr;
			leaf._parent = nullptr;
			return;
		}
		auto &branch = static_cast<Branch &>(*object);
		_clearMembership(branch._left);
		_clearMembership(branch._right);
	}

	bool BVH::empty() const noexcept
	{
		return _size == 0;
	}

	std::size_t BVH::size() const noexcept
	{
		return _size;
	}

	std::size_t BVH::height() const noexcept
	{
		return _root == nullptr ? 0 : _root->_height;
	}

	bool BVH::contains(const Leaf &leaf) const noexcept
	{
		return leaf._tree == this;
	}

	void BVH::insert(Leaf &leaf)
	{
		if (leaf._tree != nullptr)
		{
			throw std::invalid_argument("Leaf already belongs to a BVH");
		}
		const AxisAlignedBox bounds = leaf.boundingBox();
		_validateBounds(bounds);

		// Allocate before modifying membership or topology.
		Branch *branch = _root == nullptr ? nullptr : _allocateBranch();
		leaf.refreshCategoryMasks();
		leaf._indexedBounds = bounds;
		leaf._tree = this;
		_insertLeaf(leaf, branch);
		++_size;
		++_revision;
	}

	void BVH::remove(Leaf &leaf)
	{
		_requireMembership(leaf);
		_remove(leaf);
	}

	void BVH::update(Leaf &leaf)
	{
		_requireMembership(leaf);
		const AxisAlignedBox bounds = leaf.boundingBox();
		_validateBounds(bounds);
		if (bounds == leaf._indexedBounds)
		{
			return;
		}

		++_revision;
		// A local edit that remains inside its parent's previous bounds
		// cannot increase the cost of this subtree. Preserve its topology,
		// refit exact bounds and stop as soon as the union is unchanged.
		if (leaf._parent == nullptr || leaf._parent->_indexedBounds.contains(bounds))
		{
			leaf._indexedBounds = bounds;
			for (auto *parent = leaf._parent; parent != nullptr; parent = parent->_parent)
			{
				const auto merged = parent->_left->_indexedBounds.merged(parent->_right->_indexedBounds);
				if (merged == parent->_indexedBounds)
				{
					break;
				}
				parent->_indexedBounds = merged;
			}
			return;
		}

		// Reuse the detached branch directly without touching the pack allocator.
		Branch *branch = _detachLeaf(leaf);
		leaf._indexedBounds = bounds;
		_insertLeaf(leaf, branch);
	}
}
