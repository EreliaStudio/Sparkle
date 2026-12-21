#include "simulation/collision/composite_collider.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <stdexcept>
#include <utility>

#include "mesh_contact.hpp"

namespace spk
{
	namespace
	{
		void validateTransform(const Matrix4x4 &matrix)
		{
			for (std::size_t column = 0; column < 4; ++column)
			{
				for (std::size_t row = 0; row < 4; ++row)
				{
					if (!std::isfinite(matrix[column][row]))
					{
						throw std::invalid_argument("Composite mesh requires a finite affine transform");
					}
				}
			}
			if (matrix[0][3] != 0 || matrix[1][3] != 0 || matrix[2][3] != 0 || matrix[3][3] != 1)
			{
				throw std::invalid_argument("Composite mesh requires an affine transform");
			}
		}
	}

	CompositeCollider::CompositeCollider(const std::string &name) :
		Collider(name)
	{
	}

	const CompositeCollider::Part &CompositeCollider::_part(PartId id) const
	{
		const auto found = std::ranges::find(_parts, id, &Part::id);
		if (found == _parts.end())
		{
			throw std::out_of_range("Unknown composite mesh ID");
		}
		return *found;
	}

	CompositeCollider::Part &CompositeCollider::_part(PartId id)
	{
		return const_cast<Part &>(std::as_const(*this)._part(id));
	}

	CompositeCollider::PartId CompositeCollider::addMesh(Geometry::Mesh mesh, const Matrix4x4 &localTransform)
	{
		validateTransform(localTransform);
		if (_nextPartId == (std::numeric_limits<PartId>::max)())
		{
			throw std::overflow_error("Composite mesh IDs exhausted");
		}
		const auto id = _nextPartId;
		_parts.push_back({id, MeshContact::prepare(std::move(mesh)), localTransform, 0, {}, id});
		++_nextPartId;
		_notifyEdition();
		return id;
	}

	void CompositeCollider::setMesh(PartId id, Geometry::Mesh mesh)
	{
		auto &part = _part(id);
		part.mesh = MeshContact::prepare(std::move(mesh));
		part.worldBounds.reset();
		_worldParts.clear();
		_notifyEdition();
	}

	void CompositeCollider::setTransform(PartId id, const Matrix4x4 &localTransform)
	{
		validateTransform(localTransform);
		auto &part = _part(id);
		if (part.transform != localTransform)
		{
			part.transform = localTransform;
			_notifyEdition();
		}
	}

	void CompositeCollider::removeMesh(PartId id)
	{
		const auto found = std::ranges::find(_parts, id, &Part::id);
		if (found == _parts.end())
		{
			throw std::out_of_range("Unknown composite mesh ID");
		}
		_parts.erase(found);
		_worldParts.clear();
		_notifyEdition();
	}

	void CompositeCollider::clear()
	{
		if (!_parts.empty())
		{
			_parts.clear();
			_worldParts.clear();
			_notifyEdition();
		}
	}

	void CompositeCollider::_replaceModelParts(std::vector<ModelPart> parts)
	{
		std::map<std::pair<std::uint64_t, std::size_t>, std::size_t> previous;
		for (std::size_t i = 0; i < _parts.size(); ++i)
		{
			previous.emplace(std::pair{_parts[i].elementId, _parts[i].geometryIndex}, i);
		}
		std::vector<Part> next;
		next.reserve(parts.size());
		for (auto &part : parts)
		{
			validateTransform(part.transform);
			const auto existing = previous.find({part.elementId, part.geometryIndex});
			if (existing != previous.end())
			{
				auto retained = _parts[existing->second];
				if (retained.mesh.indexCount() == 0 || part.mesh.indexCount() == 0 || &retained.mesh.content() != &part.mesh.content())
				{
					retained.mesh = MeshContact::prepare(std::move(part.mesh));
					retained.worldBounds.reset();
				}
				retained.transform = part.transform;
				retained.elementName = std::move(part.elementName);
				next.push_back(std::move(retained));
			}
			else
			{
				if (_nextPartId == (std::numeric_limits<PartId>::max)())
				{
					throw std::overflow_error("Composite mesh IDs exhausted");
				}
				next.push_back({_nextPartId++, MeshContact::prepare(std::move(part.mesh)), part.transform, part.elementId, std::move(part.elementName), part.geometryIndex});
			}
		}
		_parts = std::move(next);
		_worldParts.clear();
		_notifyEdition();
	}

	std::size_t CompositeCollider::meshCount() const noexcept
	{
		return _parts.size();
	}

	const Geometry::Mesh &CompositeCollider::mesh(PartId id) const
	{
		return _part(id).mesh;
	}

	const Matrix4x4 &CompositeCollider::localTransform(PartId id) const
	{
		return _part(id).transform;
	}

	bool CompositeCollider::hasGeometry() const noexcept
	{
		return std::ranges::any_of(_parts, [](const Part &part) {
			return part.mesh.indexCount() != 0;
		});
	}

	Geometry::AxisAlignedBox CompositeCollider::_computeBoundingBox() const
	{
		_worldParts.clear();
		_worldParts.reserve(_parts.size());
		const auto world = owner() == nullptr ? Matrix4x4::identity() : owner()->transform().modelMatrix();
		std::optional<Geometry::AxisAlignedBox> result;
		for (const auto &part : _parts)
		{
			if (part.mesh.indexCount() == 0)
			{
				continue;
			}
			const auto transform = world * part.transform;
			if (!part.worldBounds || part.worldTransform != transform)
			{
				const auto bounds = MeshContact::worldBounds(part.mesh.bounds(), transform);
				if (!bounds.isValid())
				{
					throw std::invalid_argument("Composite mesh requires finite world bounds");
				}
				part.worldTransform = transform;
				part.worldBounds = bounds;
			}
			_worldParts.push_back({_participant(part.elementId, part.elementName, part.geometryIndex), *part.worldBounds, part.mesh, transform});
			result = result ? result->merged(*part.worldBounds) : *part.worldBounds;
		}
		if (!result)
		{
			throw std::logic_error("An empty composite collider has no bounding box");
		}
		return *result;
	}

	void CompositeCollider::_collectContactShapes(std::vector<ContactShape> &shapes) const
	{
		if (hasGeometry())
		{
			(void)boundingBox();
			shapes.insert(shapes.end(), _worldParts.begin(), _worldParts.end());
		}
	}

	Geometry::AxisAlignedBox CompositeCollider::meshBoundingBox(PartId id) const
	{
		if (_part(id).mesh.indexCount() == 0)
		{
			throw std::logic_error("An empty composite mesh has no bounding box");
		}
		(void)boundingBox();
		return *_part(id).worldBounds;
	}
}
