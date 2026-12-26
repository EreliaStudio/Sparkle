#pragma once

#include "core/base/contract_provider.hpp"

#include <algorithm>
#include <concepts>
#include <exception>
#include <memory>
#include <set>
#include <type_traits>
#include <typeindex>
#include <unordered_map>
#include <vector>

namespace spk
{
	template <typename TBase>
		requires std::is_polymorphic_v<TBase>
	class PolymorphicContainer
	{
	public:
		using OnElementEditionContractProvider = ContractProvider<TBase &>;
		using OnElementEditionCallback =
			typename OnElementEditionContractProvider::callback_type;
		using OnElementEditionContract =
			typename OnElementEditionContractProvider::Contract;

	private:
		struct ElementCache
		{
			std::size_t generation;
			bool removing = false;
			std::set<std::type_index> positiveHits;
			std::set<std::type_index> negativeHits;
		};

		std::vector<std::unique_ptr<TBase>> _elements;
		std::size_t _nextElementGeneration = 0;
		mutable std::unordered_map<std::type_index, std::vector<TBase *>> _cachedElementsByType;
		mutable std::unordered_map<TBase *, ElementCache> _typeidsPerElement;
		OnElementEditionContractProvider _onElementAdditionContractProvider;
		OnElementEditionContractProvider _onElementRemovalContractProvider;
		std::vector<TBase *> _pendingRemovals;
		bool _removalBatchActive = false;

		void _cachePositiveHit(
			TBase *element,
			const std::type_index &typeIndex) const
		{
			auto &hits = _typeidsPerElement.at(element).positiveHits;
			hits.insert(typeIndex);
			try
			{
				_cachedElementsByType[typeIndex].push_back(element);
			} catch (...)
			{
				hits.erase(typeIndex);
				const auto it = _cachedElementsByType.find(typeIndex);
				if (it != _cachedElementsByType.end() && it->second.empty())
				{
					_cachedElementsByType.erase(it);
				}
				throw;
			}
		}

		void _cacheNegativeHit(
			TBase *element,
			const std::type_index &typeIndex) const
		{
			_typeidsPerElement.at(element).negativeHits.insert(typeIndex);
		}

		[[nodiscard]] bool _wasParsedAs(
			TBase *element,
			const std::type_index &typeIndex) const
		{
			const ElementCache &cache = _typeidsPerElement.at(element);

			return cache.positiveHits.contains(typeIndex) ||
				   cache.negativeHits.contains(typeIndex);
		}

		void _removeFromTypeCache(
			TBase *element,
			const std::type_index &typeIndex)
		{
			auto it = _cachedElementsByType.find(typeIndex);

			if (it == _cachedElementsByType.end())
			{
				return;
			}

			std::erase(it->second, element);

			if (it->second.empty())
			{
				_cachedElementsByType.erase(it);
			}
		}

		void _removeFromTypeCaches(TBase *element)
		{
			auto it = _typeidsPerElement.find(element);

			if (it == _typeidsPerElement.end())
			{
				return;
			}

			for (const std::type_index &typeIndex : it->second.positiveHits)
			{
				_removeFromTypeCache(element, typeIndex);
			}

			_typeidsPerElement.erase(it);
		}

		void _removeFromElements(TBase *element)
		{
			std::erase_if(
				_elements,
				[element](const std::unique_ptr<TBase> &candidate) {
					return candidate.get() == element;
				});
		}

		template <typename TElementType, typename TPredicate>
		[[nodiscard]] TElementType *_findCachedElement(
			const std::type_index &typeIndex,
			const TPredicate &predicate) const
		{
			auto it = _cachedElementsByType.find(typeIndex);

			if (it == _cachedElementsByType.end())
			{
				return nullptr;
			}

			for (TBase *element : it->second)
			{
				auto *castedElement = static_cast<TElementType *>(element);

				if (predicate(castedElement))
				{
					return castedElement;
				}
			}

			return nullptr;
		}

		template <typename TElementType>
		[[nodiscard]] TElementType *_parseElement(
			TBase *element,
			const std::type_index &typeIndex) const
		{
			if (_wasParsedAs(element, typeIndex))
			{
				return nullptr;
			}

			auto *castedElement = dynamic_cast<TElementType *>(element);

			if (castedElement == nullptr)
			{
				_cacheNegativeHit(element, typeIndex);
			}
			else
			{
				_cachePositiveHit(element, typeIndex);
			}

			return castedElement;
		}

		template <typename TElementType, typename TPredicate>
		[[nodiscard]] TElementType *_findUncachedElement(
			const std::type_index &typeIndex,
			const TPredicate &predicate) const
		{
			for (const auto &element : _elements)
			{
				TElementType *result = _parseElement<TElementType>(
					element.get(),
					typeIndex);

				if (result != nullptr && predicate(result))
				{
					return result;
				}
			}

			return nullptr;
		}

		template <typename TElementType>
		void _parseAllElements(const std::type_index &typeIndex) const
		{
			for (const auto &element : _elements)
			{
				(void)_parseElement<TElementType>(element.get(), typeIndex);
			}
		}

		template <typename TElementType, typename TPredicate>
		[[nodiscard]] std::vector<TElementType *> _findCachedElements(
			const std::type_index &typeIndex,
			const TPredicate &predicate) const
		{
			std::vector<TElementType *> result;
			auto it = _cachedElementsByType.find(typeIndex);

			if (it == _cachedElementsByType.end())
			{
				return result;
			}

			result.reserve(it->second.size());

			for (TBase *element : it->second)
			{
				auto *castedElement = static_cast<TElementType *>(element);

				if (predicate(castedElement))
				{
					result.push_back(castedElement);
				}
			}

			return result;
		}

		template <typename TElementType, typename TPredicate>
		[[nodiscard]] std::vector<TElementType *> _getElements(
			const TPredicate &predicate) const
		{
			const std::type_index typeIndex = typeid(TElementType);
			_parseAllElements<TElementType>(typeIndex);

			return _findCachedElements<TElementType>(typeIndex, predicate);
		}

		template <typename TElementType>
		[[nodiscard]] static std::vector<const TElementType *> _makeConst(
			const std::vector<TElementType *> &elements)
		{
			std::vector<const TElementType *> result;
			result.reserve(elements.size());

			for (TElementType *element : elements)
			{
				result.push_back(element);
			}

			return result;
		}

	protected:
		struct ElementSnapshot
		{
			TBase *element;
			std::size_t generation;
		};

		[[nodiscard]] std::vector<ElementSnapshot> snapshotElements() const
		{
			std::vector<ElementSnapshot> result;
			result.reserve(_elements.size());
			for (const auto &element : _elements)
			{
				result.push_back({element.get(), _typeidsPerElement.at(element.get()).generation});
			}
			return result;
		}

		[[nodiscard]] bool containsSnapshotElement(const ElementSnapshot &snapshot) const
		{
			const auto it = _typeidsPerElement.find(snapshot.element);
			return it != _typeidsPerElement.end() && it->second.generation == snapshot.generation;
		}

		[[nodiscard]] OnElementEditionContract subscribeToElementAddition(
			OnElementEditionCallback callback)
		{
			return _onElementAdditionContractProvider.subscribe(callback);
		}

		[[nodiscard]] OnElementEditionContract subscribeToElementRemoval(
			OnElementEditionCallback callback)
		{
			return _onElementRemovalContractProvider.subscribe(callback);
		}

		template <typename TElementType>
			requires std::derived_from<TElementType, TBase>
		void registerElement(std::unique_ptr<TElementType> element)
		{
			std::unique_ptr<TBase> owned = std::move(element);
			TBase *elementPtr = owned.get();

			_typeidsPerElement.emplace(elementPtr, ElementCache{++_nextElementGeneration, false, {}, {}});
			try
			{
				_elements.push_back(std::move(owned));
			} catch (...)
			{
				_typeidsPerElement.erase(elementPtr);
				throw;
			}
			_onElementAdditionContractProvider.trigger(*elementPtr);
		}

		template <typename TElementType, typename... TArgs>
			requires std::derived_from<TElementType, TBase>
		TElementType &emplaceElement(TArgs &&...args)
		{
			auto element = std::make_unique<TElementType>(
				std::forward<TArgs>(args)...);

			TElementType &result = *element;

			registerElement(std::move(element));

			return result;
		}

		[[nodiscard]] bool unregisterElement(TBase &elementToRemove)
		{
			TBase *element = &elementToRemove;
			auto metadata = _typeidsPerElement.find(element);

			if (metadata == _typeidsPerElement.end() || metadata->second.removing)
			{
				return false;
			}

			// Removal observers keep observing a live element. Reentrant removals
			// are queued until the current notification batch completes so that
			// nested contract dispatch cannot outlive the owned object.
			metadata->second.removing = true;
			try
			{
				_pendingRemovals.push_back(element);
			} catch (...)
			{
				metadata->second.removing = false;
				throw;
			}
			if (_removalBatchActive)
			{
				return true;
			}

			_removalBatchActive = true;
			std::exception_ptr failure;
			try
			{
				while (!_pendingRemovals.empty())
				{
					TBase *current = _pendingRemovals.front();
					_pendingRemovals.erase(_pendingRemovals.begin());
					if (!_typeidsPerElement.contains(current))
					{
						continue;
					}
					try
					{
						_onElementRemovalContractProvider.triggerAll(*current);
					} catch (...)
					{
						if (!failure)
						{
							failure = std::current_exception();
						}
					}
					_removeFromTypeCaches(current);
					_removeFromElements(current);
				}
			} catch (...)
			{
				_removalBatchActive = false;
				throw;
			}
			_removalBatchActive = false;
			if (failure)
			{
				std::rethrow_exception(failure);
			}
			return true;
		}

		[[nodiscard]] const std::vector<std::unique_ptr<TBase>> &elements() noexcept
		{
			return _elements;
		}

		[[nodiscard]] const std::vector<std::unique_ptr<TBase>> &elements() const noexcept
		{
			return _elements;
		}

		template <typename TElementType, typename TPredicate>
			requires std::derived_from<TElementType, TBase>
		[[nodiscard]] TElementType *getElement(const TPredicate &predicate)
		{
			const std::type_index typeIndex = typeid(TElementType);

			if (auto *result = _findCachedElement<TElementType>(typeIndex, predicate))
			{
				return result;
			}

			return _findUncachedElement<TElementType>(typeIndex, predicate);
		}

		template <typename TElementType>
			requires std::derived_from<TElementType, TBase>
		[[nodiscard]] TElementType *getElement()
		{
			return getElement<TElementType>(
				[](TElementType *) {
					return true;
				});
		}

		template <typename TElementType, typename TPredicate>
			requires std::derived_from<TElementType, TBase>
		[[nodiscard]] const TElementType *getElement(const TPredicate &predicate) const
		{
			const std::type_index typeIndex = typeid(TElementType);
			auto wrappedPredicate =
				[&predicate](TElementType *element) {
					return predicate(static_cast<const TElementType *>(element));
				};

			if (auto *result = _findCachedElement<TElementType>(typeIndex, wrappedPredicate))
			{
				return result;
			}

			return _findUncachedElement<TElementType>(typeIndex, wrappedPredicate);
		}

		template <typename TElementType>
			requires std::derived_from<TElementType, TBase>
		[[nodiscard]] const TElementType *getElement() const
		{
			return getElement<TElementType>(
				[](const TElementType *) {
					return true;
				});
		}

		template <typename TElementType, typename TPredicate>
			requires std::derived_from<TElementType, TBase>
		[[nodiscard]] std::vector<TElementType *> getElements(const TPredicate &predicate)
		{
			return _getElements<TElementType>(predicate);
		}

		template <typename TElementType>
			requires std::derived_from<TElementType, TBase>
		[[nodiscard]] std::vector<TElementType *> getElements()
		{
			return getElements<TElementType>(
				[](TElementType *) {
					return true;
				});
		}

		template <typename TElementType, typename TPredicate>
			requires std::derived_from<TElementType, TBase>
		[[nodiscard]] std::vector<const TElementType *> getElements(const TPredicate &predicate) const
		{
			auto elements = _getElements<TElementType>(
				[&predicate](TElementType *element) {
					return predicate(static_cast<const TElementType *>(element));
				});

			return _makeConst(elements);
		}

		template <typename TElementType>
			requires std::derived_from<TElementType, TBase>
		[[nodiscard]] std::vector<const TElementType *> getElements() const
		{
			return getElements<TElementType>(
				[](const TElementType *) {
					return true;
				});
		}
	};
}
