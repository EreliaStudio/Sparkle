#pragma once

#include <concepts>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "core/container/named_mask.hpp"
#include "core/base/contract_provider.hpp"
#include "core/base/life_cycle.hpp"
#include "core/patterns/trait/activable_trait.hpp"
#include "core/patterns/trait/geometry_state_trait.hpp"
#include "core/patterns/trait/inherence_trait.hpp"
#include "core/patterns/trait/name_trait.hpp"
#include "core/patterns/trait/updatable_trait.hpp"
#include "core/math/rect2d.hpp"
#include "engine/ecs/behaviour_collection.hpp"
#include "engine/ecs/component_collection.hpp"
#include "engine/ecs/registry.hpp"

namespace spk
{
	struct UpdateContext;
	class Simulation;

	class Entity : public ContextualizableTrait<Simulation *>,
				   public Registry<Entity, Simulation *>::Object,
				   public InherenceTrait<Entity>,
				   public ActivableTrait,
				   public NameTrait,
				   public ComponentCollection,
				   public BehaviourCollection,
				   public GeometryStateTrait,
				   public UpdatableTrait,
				   public LifeCycle
	{
	public:
		using LayerMask = CategoryMask;
		using TagMask = CategoryMask;
		using CategoryNames = std::vector<std::string>;
		using OnCategoryEditionProvider = ContractProvider<const Entity &>;
		using OnCategoryEditionContract = OnCategoryEditionProvider::Contract;
		using OnCategoryEditionCallback = OnCategoryEditionProvider::callback_type;

	private:
		CategoryNames _layers;
		CategoryNames _tags;
		CategoryMask _layerMask;
		CategoryMask _tagMask;
		OnCategoryEditionProvider _categoryEditionProvider;

		using BehaviourCollection::registerBehaviour;
		using BehaviourCollection::unregisterBehaviour;
		using ComponentCollection::registerComponent;
		using ComponentCollection::unregisterComponent;

		InherenceTrait<Entity>::OnParentEditionContract _parentEditionContract;
		ContextualizableTrait<Simulation *>::OnContextEditionContract _parentContextEditionContract;

		void _followParentContext(Entity *parent);
		[[nodiscard]] bool _canUpdate() const override;
		void _afterGeometryChange(const spk::Rect2D &geometry) override final;
		void _afterUpdate(UpdateContext &context) override final;

	protected:
		void _onGeometryChange(const spk::Rect2D &geometry) override;

	public:
		Entity(const std::string &name, Entity *parent = nullptr);
		~Entity() override;

		void setLayers(CategoryNames layers);
		void setTags(CategoryNames tags);

		void addLayer(const std::string &layer);
		void removeLayer(const std::string &layer);
		[[nodiscard]] bool hasLayer(const std::string &layer) const;
		void addTag(const std::string &tag);
		void removeTag(const std::string &tag);
		[[nodiscard]] bool hasTag(const std::string &tag) const;

		[[nodiscard]] const CategoryNames &layers() const noexcept
		{
			return _layers;
		}
		[[nodiscard]] const CategoryNames &tags() const noexcept
		{
			return _tags;
		}
		[[nodiscard]] const CategoryMask &layerMask() const noexcept
		{
			return _layerMask;
		}
		[[nodiscard]] const CategoryMask &tagMask() const noexcept
		{
			return _tagMask;
		}
		[[nodiscard]] OnCategoryEditionContract subscribeToCategoryEdition(OnCategoryEditionCallback callback);

		template <typename TComponentType, typename... TArgs>
			requires std::derived_from<TComponentType, Component>
		TComponentType &addComponent(TArgs &&...args)
		{
			std::unique_ptr<TComponentType> component =
				std::make_unique<TComponentType>(std::forward<TArgs>(args)...);

			TComponentType &result = *component;
			// Attachment/context callbacks run during the operation; the
			// collection addition notification is the publication boundary.
			result.attach(this);
			static_cast<EntityAttachment &>(result)._collectionOwner = this;
			registerComponent(std::move(component));
			result.setGeometry(geometry());

			return result;
		}

		// Removal subscribers observe the still-live component before destruction.
		void removeComponent(Component &component)
		{
			unregisterComponent(component);
		}

		template <typename TBehaviourType, typename... TArgs>
			requires std::derived_from<TBehaviourType, Behaviour>
		TBehaviourType &addBehaviour(TArgs &&...args)
		{
			std::unique_ptr<TBehaviourType> behaviour =
				std::make_unique<TBehaviourType>(std::forward<TArgs>(args)...);

			TBehaviourType &result = *behaviour;
			result.attach(this);
			static_cast<EntityAttachment &>(result)._collectionOwner = this;
			registerBehaviour(std::move(behaviour));
			result.setGeometry(geometry());

			return result;
		}

		void removeBehaviour(Behaviour &behaviour)
		{
			unregisterBehaviour(behaviour);
		}

		[[nodiscard]] bool isEffectivelyActive() const;
	};
}
