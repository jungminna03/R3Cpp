// R3Cpp - C++ port of Cysharp/R3 (https://github.com/Cysharp/R3)
// Copyright (c) 2024 Cysharp, Inc. / Copyright (c) 2026 jungminna03. MIT License.
#pragma once

#include <optional>
#include <vector>
#include "R3/Observable.hpp"

namespace R3
{
	namespace Detail
	{
		// The observer list + completion state shared by Subject, BehaviorSubject and ReactiveProperty.
		//   - Observers added while publishing do not receive the value being published (R3 versioning semantics).
		//   - Destroying the core (last handle dropped) disposes the observers silently, like a C# subject being collected.
		template <class T>
		class ObserverList
		{
		public:
			enum class State
			{
				Active,
				CompletedSuccess,
				CompletedFailure,
				Disposed,
			};

			struct Node final : IDisposable, SubscriptionTag
			{
				std::weak_ptr<ObserverList*> owner; // points at the list while it is alive
				std::shared_ptr<Observer<T>> observer;
				bool disposed = false;

				void Dispose() override
				{
					if (disposed)
					{
						return;
					}
					disposed = true;
					if (auto list = owner.lock())
					{
						(*list)->Remove(this);
					}
				}
			};

			ObserverList()
				: m_self{ Detail::MakeShared<ObserverList*>(this) } {}

			ObserverList(const ObserverList&) = delete;
			ObserverList& operator=(const ObserverList&) = delete;

			~ObserverList()
			{
				m_self.reset(); // nodes can no longer reach this list
				auto nodes = std::exchange(m_nodes, {});
				for (const auto& node : nodes)
				{
					if (!node->disposed)
					{
						node->disposed = true;
						node->observer->OnSourceReleased(); // silent: no OnCompleted, but the whole chain is freed
					}
				}
			}

			State GetState() const noexcept { return m_state; }
			bool IsCompleted() const noexcept { return m_state == State::CompletedSuccess || m_state == State::CompletedFailure; }
			bool IsDisposed() const noexcept { return m_state == State::Disposed; }
			bool IsCompletedOrDisposed() const noexcept { return m_state != State::Active; }
			const Result& CompletedResult() const noexcept { return m_result; }

			void ThrowIfDisposed() const
			{
				if (IsDisposed())
				{
					RecordError(&DiagnosticsState::objectDisposedExceptions, "ObjectDisposedException: a disposed Subject / ReactiveProperty was used");
					throw ObjectDisposedException{};
				}
			}

			std::size_t Count() const noexcept { return m_nodes.size(); }

			Disposable Add(std::shared_ptr<Observer<T>> observer)
			{
				auto node = Detail::MakeShared<Node>();
				node->owner = m_self;
				node->observer = std::move(observer);
				m_nodes.push_back(node);
				return Disposable{ node };
			}

			void PublishOnNext(const T& value)
			{
				const auto snapshot = m_nodes;
				for (const auto& node : snapshot)
				{
					if (!node->disposed)
					{
						node->observer->OnNext(value);
					}
				}
			}

			void PublishOnErrorResume(const std::exception_ptr& error)
			{
				const auto snapshot = m_nodes;
				for (const auto& node : snapshot)
				{
					if (!node->disposed)
					{
						node->observer->OnErrorResume(error);
					}
				}
			}

			// Returns false if already completed / disposed.
			bool PublishOnCompleted(const Result& result)
			{
				ThrowIfDisposed();
				if (IsCompleted())
				{
					return false;
				}
				m_state = result.IsSuccess() ? State::CompletedSuccess : State::CompletedFailure;
				m_result = result;
				const auto snapshot = std::exchange(m_nodes, {});
				for (const auto& node : snapshot)
				{
					if (!node->disposed)
					{
						node->observer->OnCompleted(result);
					}
				}
				return true;
			}

			// Dispose(true) completes the observers first (R3 Subject.Dispose()).
			void Dispose(bool callOnCompleted)
			{
				if (m_state == State::Disposed)
				{
					return;
				}
				const bool alreadyCompleted = IsCompleted();
				m_state = State::Disposed;
				const auto snapshot = std::exchange(m_nodes, {});
				for (const auto& node : snapshot)
				{
					if (node->disposed)
					{
						continue;
					}
					if (!alreadyCompleted && callOnCompleted)
					{
						node->observer->OnCompleted();
					}
					else
					{
						node->observer->OnSourceReleased();
					}
				}
			}

		private:
			void Remove(Node* node)
			{
				if (IsCompletedOrDisposed())
				{
					return;
				}
				std::erase_if(m_nodes, [node](const std::shared_ptr<Node>& n) { return n.get() == node; });
			}

			std::shared_ptr<ObserverList*> m_self;
			std::vector<std::shared_ptr<Node>> m_nodes;
			State m_state = State::Active;
			Result m_result;
		};

		template <class T>
		class SubjectCore final : public ObservableBase<T>
		{
		public:
			void OnNext(const T& value)
			{
				m_observers.ThrowIfDisposed();
				if (m_observers.IsCompleted())
				{
					return;
				}
				m_observers.PublishOnNext(value);
			}

			void OnErrorResume(std::exception_ptr error)
			{
				m_observers.ThrowIfDisposed();
				if (m_observers.IsCompleted())
				{
					return;
				}
				m_observers.PublishOnErrorResume(error);
			}

			void OnCompleted(Result result) { m_observers.PublishOnCompleted(result); }
			void Dispose(bool callOnCompleted) { m_observers.Dispose(callOnCompleted); }
			bool IsDisposed() const noexcept { return m_observers.IsDisposed(); }
			std::size_t ObserverCount() const noexcept { return m_observers.Count(); }

		protected:
			Disposable SubscribeCore(std::shared_ptr<Observer<T>> observer) override
			{
				m_observers.ThrowIfDisposed();
				if (m_observers.IsCompleted())
				{
					observer->OnCompleted(m_observers.CompletedResult());
					return Disposable::Empty;
				}
				return m_observers.Add(std::move(observer));
			}

		private:
			ObserverList<T> m_observers;
		};

		template <class T>
		class BehaviorSubjectCore final : public ObservableBase<T>
		{
		public:
			explicit BehaviorSubjectCore(T value)
				: m_value{ std::move(value) } {}

			const T& Value() const
			{
				m_observers.ThrowIfDisposed();
				return m_value;
			}

			void OnNext(const T& value)
			{
				m_observers.ThrowIfDisposed();
				if (m_observers.IsCompleted())
				{
					return;
				}
				m_value = value;
				m_observers.PublishOnNext(m_value);
			}

			void OnErrorResume(std::exception_ptr error)
			{
				m_observers.ThrowIfDisposed();
				if (m_observers.IsCompleted())
				{
					return;
				}
				m_observers.PublishOnErrorResume(error);
			}

			void OnCompleted(Result result) { m_observers.PublishOnCompleted(result); }
			void Dispose(bool callOnCompleted) { m_observers.Dispose(callOnCompleted); }
			bool IsDisposed() const noexcept { return m_observers.IsDisposed(); }

		protected:
			Disposable SubscribeCore(std::shared_ptr<Observer<T>> observer) override
			{
				m_observers.ThrowIfDisposed();
				if (m_observers.IsCompleted())
				{
					observer->OnCompleted(m_observers.CompletedResult());
					return Disposable::Empty;
				}
				observer->OnNext(m_value);
				return m_observers.Add(std::move(observer));
			}

		private:
			T m_value;
			ObserverList<T> m_observers;
		};
	}

	// R3 Subject<T>: push values by hand to every subscriber. A handle: copies share the same subject.
	//   Subject<int> subject;
	//   subject.Subscribe([](int x) { ... });
	//   subject.OnNext(10);
	template <class T>
	class Subject : public Observable<T>
	{
	public:
		Subject()
			: Observable<T>{ Detail::MakeShared<Detail::SubjectCore<T>>() } {}

		void OnNext(const T& value) const { Core().OnNext(value); }
		void OnErrorResume(std::exception_ptr error) const { Core().OnErrorResume(std::move(error)); }
		void OnCompleted(Result result = Result::Success) const { Core().OnCompleted(std::move(result)); }

		// Completes the observers (unless callOnCompleted is false), then rejects further use.
		void Dispose(bool callOnCompleted = true) const { Core().Dispose(callOnCompleted); }
		bool IsDisposed() const noexcept { return Core().IsDisposed(); }

		std::size_t ObserverCount() const noexcept { return Core().ObserverCount(); }

		Observable<T> AsObservable() const { return Observable<T>{ this->m_source }; }

	private:
		Detail::SubjectCore<T>& Core() const noexcept { return static_cast<Detail::SubjectCore<T>&>(*this->m_source); }
	};

	// R3 BehaviorSubject<T>: a Subject that remembers the latest value and sends it to new subscribers.
	template <class T>
	class BehaviorSubject : public Observable<T>
	{
	public:
		explicit BehaviorSubject(T initialValue)
			: Observable<T>{ Detail::MakeShared<Detail::BehaviorSubjectCore<T>>(std::move(initialValue)) } {}

		const T& Value() const { return Core().Value(); }

		void OnNext(const T& value) const { Core().OnNext(value); }
		void OnErrorResume(std::exception_ptr error) const { Core().OnErrorResume(std::move(error)); }
		void OnCompleted(Result result = Result::Success) const { Core().OnCompleted(std::move(result)); }
		void Dispose(bool callOnCompleted = true) const { Core().Dispose(callOnCompleted); }
		bool IsDisposed() const noexcept { return Core().IsDisposed(); }

		Observable<T> AsObservable() const { return Observable<T>{ this->m_source }; }

	private:
		Detail::BehaviorSubjectCore<T>& Core() const noexcept { return static_cast<Detail::BehaviorSubjectCore<T>&>(*this->m_source); }
	};
}
