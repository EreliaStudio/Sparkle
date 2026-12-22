#pragma once

#include "core/base/concept.hpp"
#include "core/base/contract_provider.hpp"

#include <stdexcept>
#include <utility>

namespace spk
{
	class EntityAttachment;

	template <typename TContext>
		requires Hashable<TContext>
	class ContextualizableTrait
	{
	public:
		using Context = TContext;
		using OnContextEditionContractProvider = ContractProvider<const TContext &, const TContext &>;
		using OnContextEditionContract = typename OnContextEditionContractProvider::Contract;
		using OnContextEditionCallback = typename OnContextEditionContractProvider::callback_type;

	private:
		friend class EntityAttachment;

		TContext _context;
		bool _changingContext = false;
		OnContextEditionContractProvider _onContextEditionContractProvider;

		// Only EntityAttachment may bypass public context validation to
		// follow a committed owner transition.
		void _changeContext(const TContext &newContext)
		{
			if (_context == newContext)
			{
				return;
			}
			if (_changingContext)
			{
				throw std::logic_error("Cannot change a context during its own edition");
			}

			const TContext previous = _context;
			const TContext next = newContext;
			_changingContext = true;
			try
			{
				_context = next;
				_onContextEditionContractProvider.triggerAll(previous, next);
			} catch (...)
			{
				_changingContext = false;
				throw;
			}
			_changingContext = false;
		}

	protected:
		virtual void _validateContextChange(const TContext &) const
		{
		}

	public:
		explicit ContextualizableTrait(const TContext &context = {}) :
			_context(context)
		{
		}

		virtual ~ContextualizableTrait() = default;

		[[nodiscard]] OnContextEditionContract subscribeToContextEdition(OnContextEditionCallback callback)
		{
			return _onContextEditionContractProvider.subscribe(std::move(callback));
		}

		// Storage is committed before notifying subscribers. A failing
		// observer does not veto the edition or stop other observers.
		void changeContext(const TContext &newContext)
		{
			_validateContextChange(newContext);
			_changeContext(newContext);
		}

		[[nodiscard]] const TContext &context() const
		{
			return _context;
		}
	};
}
