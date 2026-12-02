// R3Cpp - C++ port of Cysharp/R3 (https://github.com/Cysharp/R3)
// Copyright (c) 2024 Cysharp, Inc. / Copyright (c) 2026 jungminna03. MIT License.
#pragma once

#include <optional>
#include <vector>
#include "R3/Observable.hpp"

// Observable -> UniTask: FirstAsync, LastAsync, WaitAsync, ToArrayAsync ...

namespace R3
{
	namespace Detail
	{
		// An observer that completes a UniTask (R3: TaskObserverBase). Canceling the token disposes the subscription
		// and cancels the task.
		template <class T, class TTask>
		class TaskObserverBase : public Observer<T>
		{
		public:
			TaskObserverBase()
				: m_core{ Detail::MakeShared<UniTaskCore<TTask>>() } {}

			UniTask<TTask> Task() const { return UniTask<TTask>{ m_core }; }

			// Call right after make_shared, before subscribing.
			void RegisterCancellation(const CancellationToken& cancellationToken)
			{
				if (!cancellationToken.CanBeCanceled())
				{
					return;
				}
				std::weak_ptr<Observer<T>> weakSelf = this->shared_from_this();
				std::weak_ptr<UniTaskCore<TTask>> weakCore = m_core;
				m_registration = cancellationToken.Register([weakSelf, weakCore] {
					if (auto self = weakSelf.lock())
					{
						self->Dispose();
					}
					if (auto core = weakCore.lock())
					{
						core->TrySetCanceled();
					}
				});
			}

		protected:
			void DisposeCore() override { std::exchange(m_registration, {}).Dispose(); }

			void TrySetResult(TaskStorage<TTask> value = {})
			{
				auto core = m_core;
				this->Dispose();
				core->TrySetResult(std::move(value));
			}

			void TrySetException(std::exception_ptr error)
			{
				auto core = m_core;
				this->Dispose();
				core->TrySetException(std::move(error));
			}

		private:
			std::shared_ptr<UniTaskCore<TTask>> m_core;
			CancellationTokenRegistration m_registration;
		};

		enum class FirstLastOperation
		{
			First,
			Last,
		};

		template <class T, class Predicate>
		class FirstLastObserver final : public TaskObserverBase<T, T>
		{
		public:
			FirstLastObserver(FirstLastOperation operation, std::optional<T> defaultValue, Predicate predicate)
				: m_operation{ operation }, m_defaultValue{ std::move(defaultValue) }, m_predicate{ std::move(predicate) } {}

		protected:
			void OnNextCore(const T& value) override
			{
				if (!m_predicate(value))
				{
					return;
				}
				if (m_operation == FirstLastOperation::First)
				{
					this->TrySetResult(value);
					return;
				}
				m_latest = value;
			}

			void OnErrorResumeCore(std::exception_ptr error) override { this->TrySetException(std::move(error)); }

			void OnCompletedCore(Result result) override
			{
				if (result.IsFailure())
				{
					this->TrySetException(result.Exception());
					return;
				}
				if (m_latest)
				{
					this->TrySetResult(std::move(*m_latest));
					return;
				}
				if (m_defaultValue)
				{
					this->TrySetResult(std::move(*m_defaultValue));
					return;
				}
				this->TrySetException(std::make_exception_ptr(InvalidOperationException{ "Sequence contains no matching element." }));
			}

		private:
			FirstLastOperation m_operation;
			std::optional<T> m_defaultValue;
			Predicate m_predicate;
			std::optional<T> m_latest;
		};

		template <class T>
		class WaitObserver final : public TaskObserverBase<T, void>
		{
		protected:
			void OnNextCore(const T&) override {}
			void OnErrorResumeCore(std::exception_ptr error) override { this->TrySetException(std::move(error)); }

			void OnCompletedCore(Result result) override
			{
				if (result.IsFailure())
				{
					this->TrySetException(result.Exception());
					return;
				}
				this->TrySetResult();
			}
		};

		template <class T>
		class ToArrayObserver final : public TaskObserverBase<T, std::vector<T>>
		{
		protected:
			void OnNextCore(const T& value) override { m_values.push_back(value); }
			void OnErrorResumeCore(std::exception_ptr error) override { this->TrySetException(std::move(error)); }

			void OnCompletedCore(Result result) override
			{
				if (result.IsFailure())
				{
					this->TrySetException(result.Exception());
					return;
				}
				this->TrySetResult(std::move(m_values));
			}

		private:
			std::vector<T> m_values;
		};

		template <class TTask, class Observer, class T>
		UniTask<TTask> RunTaskObserver(const Observable<T>& source, std::shared_ptr<Observer> observer, const CancellationToken& cancellationToken)
		{
			if (cancellationToken.IsCancellationRequested())
			{
				return UniTask<>::FromCanceled<TTask>();
			}
			observer->RegisterCancellation(cancellationToken);
			UniTask<TTask> task = observer->Task();
			source.Subscribe(std::move(observer));
			return task;
		}

		struct AlwaysTrue
		{
			template <class T>
			bool operator()(const T&) const noexcept { return true; }
		};
	}

	template <class T>
	UniTask<T> Observable<T>::FirstAsync(CancellationToken cancellationToken) const
	{
		return FirstAsync(Detail::AlwaysTrue{}, std::move(cancellationToken));
	}

	template <class T>
	template <class Predicate>
		requires std::is_invocable_r_v<bool, Predicate&, const T&>
	UniTask<T> Observable<T>::FirstAsync(Predicate predicate, CancellationToken cancellationToken) const
	{
		ThrowIfNull();
		auto observer = Detail::MakeShared<Detail::FirstLastObserver<T, Predicate>>(Detail::FirstLastOperation::First, std::nullopt, std::move(predicate));
		return Detail::RunTaskObserver<T>(*this, std::move(observer), cancellationToken);
	}

	template <class T>
	UniTask<T> Observable<T>::FirstOrDefaultAsync(T defaultValue, CancellationToken cancellationToken) const
	{
		ThrowIfNull();
		auto observer = Detail::MakeShared<Detail::FirstLastObserver<T, Detail::AlwaysTrue>>(Detail::FirstLastOperation::First, std::move(defaultValue), Detail::AlwaysTrue{});
		return Detail::RunTaskObserver<T>(*this, std::move(observer), cancellationToken);
	}

	template <class T>
	UniTask<T> Observable<T>::LastAsync(CancellationToken cancellationToken) const
	{
		ThrowIfNull();
		auto observer = Detail::MakeShared<Detail::FirstLastObserver<T, Detail::AlwaysTrue>>(Detail::FirstLastOperation::Last, std::nullopt, Detail::AlwaysTrue{});
		return Detail::RunTaskObserver<T>(*this, std::move(observer), cancellationToken);
	}

	template <class T>
	UniTask<T> Observable<T>::LastOrDefaultAsync(T defaultValue, CancellationToken cancellationToken) const
	{
		ThrowIfNull();
		auto observer = Detail::MakeShared<Detail::FirstLastObserver<T, Detail::AlwaysTrue>>(Detail::FirstLastOperation::Last, std::move(defaultValue), Detail::AlwaysTrue{});
		return Detail::RunTaskObserver<T>(*this, std::move(observer), cancellationToken);
	}

	template <class T>
	UniTask<void> Observable<T>::WaitAsync(CancellationToken cancellationToken) const
	{
		ThrowIfNull();
		return Detail::RunTaskObserver<void>(*this, Detail::MakeShared<Detail::WaitObserver<T>>(), cancellationToken);
	}

	template <class T>
	UniTask<std::vector<T>> Observable<T>::ToArrayAsync(CancellationToken cancellationToken) const
	{
		ThrowIfNull();
		return Detail::RunTaskObserver<std::vector<T>>(*this, Detail::MakeShared<Detail::ToArrayObserver<T>>(), cancellationToken);
	}
}
