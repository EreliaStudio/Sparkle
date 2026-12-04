#pragma once

#include <cstdint>
#include <exception>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

namespace spk
{
	template <typename... TArguments>
	class ContractProvider final
	{
		static_assert((!std::is_rvalue_reference_v<TArguments> && ...), "Use a value or lvalue-reference callback argument instead of an rvalue reference");

	public:
		using callback_type = std::function<void(TArguments...)>;

	private:
		using stored_arguments_type = std::tuple<TArguments...>;

		struct State;

		struct Registration final
		{
			callback_type callback;
			std::weak_ptr<State> state;
			bool active = true;
		};

	public:
		class Contract final
		{
		public:
			Contract() = default;
			~Contract()
			{
				resign();
			}

			Contract(const Contract &) = delete;
			Contract &operator=(const Contract &) = delete;

			Contract(Contract &&) noexcept = default;
			Contract &operator=(Contract &&other) noexcept
			{
				if (this != &other)
				{
					resign();
					_registration = std::move(other._registration);
				}
				return *this;
			}

			void resign() noexcept
			{
				const std::shared_ptr<Registration> registration = _registration.lock();
				_registration.reset();
				if (registration == nullptr)
				{
					return;
				}

				if (const std::shared_ptr<State> state = registration->state.lock(); state != nullptr)
				{
					state->requestRemoval(registration);
				}
			}

			[[nodiscard]] bool isValid() const noexcept
			{
				const std::shared_ptr<Registration> registration = _registration.lock();
				if (registration == nullptr)
				{
					return false;
				}

				if (const std::shared_ptr<State> state = registration->state.lock(); state != nullptr)
				{
					return state->isRegistrationActive(registration);
				}

				return false;
			}

			[[nodiscard]] explicit operator bool() const noexcept
			{
				return isValid();
			}

		private:
			friend class ContractProvider;

			explicit Contract(const std::shared_ptr<Registration> &registration) noexcept :
				_registration(registration)
			{
			}

			std::weak_ptr<Registration> _registration;
		};

		ContractProvider() :
			_state(std::make_shared<State>())
		{
		}

		~ContractProvider()
		{
			_state->requestInvalidation();
		}

		ContractProvider(const ContractProvider &) = delete;
		ContractProvider(ContractProvider &&) = delete;
		ContractProvider &operator=(const ContractProvider &) = delete;
		ContractProvider &operator=(ContractProvider &&) = delete;

		[[nodiscard]] Contract subscribe(callback_type callback)
		{
			auto registration = std::make_shared<Registration>(Registration{std::move(callback), _state, true});
			_state->requestAddition(registration);
			return Contract(registration);
		}

		void trigger(TArguments... arguments)
		{
			_state->trigger(stored_arguments_type(std::forward<TArguments>(arguments)...));
		}

		// Dispatch every live subscriber, then rethrow the first failure.
		// Use for committed state changes that must reach all dependants.
		void triggerAll(TArguments... arguments)
		{
			_state->trigger(stored_arguments_type(std::forward<TArguments>(arguments)...), true);
		}

		void invalidate() noexcept
		{
			_state->requestInvalidation();
		}

		[[nodiscard]] bool empty() const noexcept
		{
			return _state->empty();
		}

	private:
		enum class MutationKind : std::uint8_t
		{
			Addition,
			Removal,
			Invalidation
		};

		struct Mutation final
		{
			MutationKind kind;
			std::shared_ptr<Registration> registration;
		};

		struct State final : std::enable_shared_from_this<State>
		{
			void requestAddition(const std::shared_ptr<Registration> &registration)
			{
				const std::scoped_lock lock(mutex);
				if (dispatching)
				{
					mutations.push_back(Mutation{MutationKind::Addition, registration});
					return;
				}
				registrations.push_back(registration);
			}

			void requestRemoval(const std::shared_ptr<Registration> &registration) noexcept
			{
				const std::scoped_lock lock(mutex);
				if (!registration->active)
				{
					return;
				}

				if (dispatching)
				{
					registration->active = false;
					try
					{
						mutations.push_back(Mutation{MutationKind::Removal, registration});
					} catch (...)
					{
						std::terminate();
					}
					return;
				}
				remove(registration);
			}

			void requestInvalidation() noexcept
			{
				const std::scoped_lock lock(mutex);
				if (dispatching)
				{
					for (const std::shared_ptr<Registration> &registration : registrations)
					{
						registration->active = false;
					}
					try
					{
						mutations.push_back(Mutation{MutationKind::Invalidation, nullptr});
					} catch (...)
					{
						std::terminate();
					}
					return;
				}
				invalidateImmediately();
			}

			void trigger(stored_arguments_type &&arguments, bool continueOnFailure = false)
			{
				const std::shared_ptr<State> dispatchLifetime = this->shared_from_this();
				const std::scoped_lock lock(mutex);
				if (dispatching)
				{
					pendingArguments.emplace(std::move(arguments));
					pendingContinuesOnFailure = continueOnFailure;
					return;
				}
				if (registrations.empty())
				{
					return;
				}
				dispatching = true;
				try
				{
					dispatchLoop(std::move(arguments), continueOnFailure);
					dispatching = false;
				} catch (...)
				{
					recoverFromDispatchFailure();
					throw;
				}
			}

			[[nodiscard]] bool empty() const noexcept
			{
				const std::scoped_lock lock(mutex);
				for (const std::shared_ptr<Registration> &registration : registrations)
				{
					if (registration->active)
					{
						return false;
					}
				}
				for (const Mutation &mutation : mutations)
				{
					if (mutation.kind == MutationKind::Addition && mutation.registration->active)
					{
						return false;
					}
				}
				return true;
			}

			[[nodiscard]] bool isRegistrationActive(
				const std::shared_ptr<Registration> &registration) const noexcept
			{
				const std::scoped_lock lock(mutex);
				return registration->active;
			}

		private:
			void dispatchLoop(stored_arguments_type &&arguments, bool continueOnFailure)
			{
				std::optional<stored_arguments_type> currentArguments;
				currentArguments.emplace(std::move(arguments));
				std::exception_ptr failure;
				while (true)
				{
					auto currentFailure = dispatch(*currentArguments, continueOnFailure);
					if (!failure)
					{
						failure = currentFailure;
					}
					applyMutations();
					if (!pendingArguments.has_value())
					{
						if (failure)
						{
							std::rethrow_exception(failure);
						}
						return;
					}
					currentArguments.emplace(std::move(*pendingArguments));
					continueOnFailure = pendingContinuesOnFailure;
					pendingArguments.reset();
				}
			}

			void recoverFromDispatchFailure() noexcept
			{
				pendingArguments.reset();
				try
				{
					applyMutations();
				} catch (...)
				{
					std::terminate();
				}
				dispatching = false;
			}

			std::exception_ptr dispatch(stored_arguments_type &arguments, bool continueOnFailure)
			{
				std::exception_ptr failure;
				// The recursive lock is held and dispatching is true. Every
				// mutation of the registration vector is deferred until this
				// pass ends, so a separate allocating snapshot is unnecessary.
				for (const std::shared_ptr<Registration> &registration : registrations)
				{
					if (registration->active)
					{
						try
						{
							std::apply(registration->callback, arguments);
						} catch (...)
						{
							if (!continueOnFailure)
							{
								throw;
							}
							if (!failure)
							{
								failure = std::current_exception();
							}
						}
					}
				}
				return failure;
			}

			void applyMutations()
			{
				std::vector<Mutation> requested = std::move(mutations);
				mutations.clear();
				for (Mutation &mutation : requested)
				{
					switch (mutation.kind)
					{
					case MutationKind::Addition:
						registrations.push_back(std::move(mutation.registration));
						break;
					case MutationKind::Removal:
						remove(mutation.registration);
						break;
					case MutationKind::Invalidation:
						invalidateImmediately();
						break;
					}
				}
			}

			void remove(const std::shared_ptr<Registration> &removed) noexcept
			{
				removed->active = false;
				removed->callback = nullptr;
				std::erase(registrations, removed);
			}

			void invalidateImmediately() noexcept
			{
				for (const std::shared_ptr<Registration> &registration : registrations)
				{
					registration->active = false;
					registration->callback = nullptr;
				}
				registrations.clear();
			}

			mutable std::recursive_mutex mutex;
			std::vector<std::shared_ptr<Registration>> registrations;
			std::vector<Mutation> mutations;
			std::optional<stored_arguments_type> pendingArguments;
			bool dispatching = false;
			bool pendingContinuesOnFailure = false;
		};

		std::shared_ptr<State> _state;
	};
}
