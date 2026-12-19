#pragma once

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <unordered_map>
#include <utility>

#include "engine/model3d/object_headless.hpp"
#include "engine/rendering/engine_view.hpp"
#include "engine/rendering/render_snapshot.hpp"

namespace spk::Model3D
{
	template <typename TGraphics>
	concept SimpleObjectGraphics = requires(
		TGraphics &graphics,
		RenderSnapshot::Builder &builder,
		const Matrix4x4 &transform) {
		{ graphics.buildRenderSnapshot(builder, transform) } -> std::same_as<void>;
	};

	template <typename TGraphics>
	concept ViewObjectGraphics = requires(
		TGraphics &graphics,
		RenderSnapshot::Builder &builder,
		const Matrix4x4 &transform,
		const EngineView::CaptureContext &context) {
		{ graphics.buildRenderSnapshot(builder, transform, context) } -> std::same_as<void>;
	};

	template <typename TGraphics>
	concept SystemObjectGraphics = requires {
		typename TGraphics::RenderingSystem;
	};

	template <typename TGraphics>
	concept ObjectGraphics = requires {
		typename TGraphics::ElementType;
		requires std::derived_from<typename TGraphics::ElementType, Blueprint::Element>;
		requires std::constructible_from<TGraphics, const typename TGraphics::ElementType &>;
	} && (SimpleObjectGraphics<TGraphics> || ViewObjectGraphics<TGraphics> || SystemObjectGraphics<TGraphics>);

	template <ObjectGraphics TGraphics>
	class Object : public ObjectHeadless
	{
	public:
		using ElementType = typename TGraphics::ElementType;
		using ElementNode = ObjectHeadless::ElementNode;

	private:
		struct GraphicsEntry
		{
			std::unique_ptr<TGraphics> graphics;
			const Blueprint::Element *definition;
			const ObjectHeadless *instance;
			std::uint64_t generation;
		};

		mutable std::unordered_map<const ElementNode *, GraphicsEntry> _graphics;
		mutable std::uint64_t _generation = 0;

		[[nodiscard]] TGraphics *_prepare(const ElementNode &node) const
		{
			const auto *typed = dynamic_cast<const ElementType *>(&node.definition());
			if (typed == nullptr)
			{
				return nullptr;
			}
			auto it = _graphics.find(&node);
			if (it != _graphics.end() &&
				(it->second.definition != &node.definition() || it->second.instance != &node.instance()))
			{
				_graphics.erase(it);
				it = _graphics.end();
			}
			if (it == _graphics.end())
			{
				auto graphics = std::make_unique<TGraphics>(*typed);
				it = _graphics.emplace(&node, GraphicsEntry{std::move(graphics), &node.definition(), &node.instance(), _generation}).first;
			}
			it->second.generation = _generation;
			return it->second.graphics.get();
		}

		template <typename TCapture>
		void _collect(const Attachable &node, const TCapture &capture) const
		{
			if (const auto *element = dynamic_cast<const ElementNode *>(&node))
			{
				if (TGraphics *graphics = _prepare(*element))
				{
					capture(*graphics, *element);
				}
			}
			for (const Attachable *child : node.children())
			{
				_collect(*child, capture);
			}
		}

		void _nextGeneration() const
		{
			if (_generation == std::numeric_limits<std::uint64_t>::max())
			{
				_graphics.clear();
				_generation = 0;
			}
			++_generation;
		}

		void _prune() const
		{
			std::erase_if(_graphics, [this](const auto &entry) {
				return entry.second.generation != _generation;
			});
		}

		template <typename TCapture>
		void _refresh(const TCapture &capture) const
		{
			_nextGeneration();
			_collect(*this, capture);
			_prune();
		}

		void _rebindMovedOwner(const ObjectHeadless *previous) noexcept
		{
			for (auto &entry : _graphics)
			{
				if (entry.second.instance == previous)
				{
					entry.second.instance = this;
				}
			}
		}

	public:
		explicit Object(Blueprint blueprint) :
			ObjectHeadless(std::move(blueprint))
		{
		}

		explicit Object(const ObjectHeadless &puppet) :
			ObjectHeadless(puppet)
		{
		}

		explicit Object(ObjectHeadless &&puppet) :
			ObjectHeadless(std::move(puppet))
		{
		}

		Object(const Object &other) :
			ObjectHeadless(other)
		{
		}

		Object &operator=(const Object &other)
		{
			if (this != &other)
			{
				ObjectHeadless::operator=(other);
				_graphics.clear();
				_generation = 0;
			}
			return *this;
		}

		Object(Object &&other) :
			ObjectHeadless(std::move(other)),
			_graphics(std::move(other._graphics)),
			_generation(std::exchange(other._generation, 0))
		{
			_rebindMovedOwner(&other);
		}

		Object &operator=(Object &&other)
		{
			if (this != &other)
			{
				ObjectHeadless::operator=(std::move(other));
				_graphics = std::move(other._graphics);
				_generation = std::exchange(other._generation, 0);
				other._graphics.clear();
				_rebindMovedOwner(&other);
			}
			return *this;
		}

		[[nodiscard]] std::size_t graphicsCount() const noexcept
		{
			return _graphics.size();
		}

		[[nodiscard]] TGraphics *graphics(const ElementNode &node) noexcept
		{
			const auto it = _graphics.find(&node);
			return it == _graphics.end() ? nullptr : it->second.graphics.get();
		}

		[[nodiscard]] const TGraphics *graphics(const ElementNode &node) const noexcept
		{
			return const_cast<Object *>(this)->graphics(node);
		}

		void synchronize() const
		{
			_refresh([](TGraphics &, const ElementNode &) {
			});
		}

		void buildRenderSnapshot(
			RenderSnapshot::Builder &builder,
			const Matrix4x4 &transform = Matrix4x4::identity()) const
			requires SimpleObjectGraphics<TGraphics>
		{
			_refresh([&](TGraphics &graphics, const ElementNode &element) {
				graphics.buildRenderSnapshot(builder, transform * element.globalTransform());
			});
		}

		// Traverse the same cached graphics used by snapshot capture. Systems
		// can batch parts from multiple models without creating child entities.
		template <typename TVisitor>
		void visitGraphics(const Matrix4x4 &world, const TVisitor &visitor) const
		{
			_refresh([&](const TGraphics &graphics, const ElementNode &element) {
				visitor(graphics, world * element.globalTransform());
			});
		}

		// View-aware graphics consume world matrices and the actual camera,
		// lighting and render-pass context, rather than a preprojected matrix.
		void buildViewRenderSnapshot(
			RenderSnapshot::Builder &builder,
			const Matrix4x4 &world,
			const EngineView::CaptureContext &context) const
			requires SimpleObjectGraphics<TGraphics> || ViewObjectGraphics<TGraphics>
		{
			if constexpr (ViewObjectGraphics<TGraphics>)
			{
				_refresh([&](TGraphics &graphics, const ElementNode &element) {
					graphics.buildRenderSnapshot(builder, world * element.globalTransform(), context);
				});
			}
			else
			{
				buildRenderSnapshot(builder, context.viewProjectionMatrix * world);
			}
		}
	};
}
