// R3Cpp - C++ port of Cysharp/R3 (https://github.com/Cysharp/R3)
// Copyright (c) 2024 Cysharp, Inc. / Copyright (c) 2026 jungminna03. MIT License.
#pragma once

#include <algorithm>
#include <vector>
#include "R3/Disposable.hpp"

namespace R3
{
	// A group of disposables (R3: CompositeDisposable).
	//   - Clear(): disposes everything and empties the group (it can be reused).
	//   - Dispose(): disposes everything; anything added afterwards is disposed immediately.
	//   - C++ difference: the destructor calls Dispose() (RAII), so a member CompositeDisposable cleans up with its owner.
	class CompositeDisposable final : public IDisposable
	{
	public:
		CompositeDisposable() = default;

		CompositeDisposable(std::initializer_list<Disposable> disposables)
			: m_disposables{ disposables } {}

		CompositeDisposable(const CompositeDisposable&) = delete;
		CompositeDisposable& operator=(const CompositeDisposable&) = delete;

		~CompositeDisposable() override { Dispose(); }

		bool IsDisposed() const noexcept { return m_disposed; }
		std::size_t Count() const noexcept { return m_disposables.size(); }

		void Add(Disposable disposable)
		{
			if (disposable.IsEmpty())
			{
				return;
			}
			if (m_disposed)
			{
				disposable.Dispose();
				return;
			}
			m_disposables.push_back(std::move(disposable));
		}

		// Removes and disposes the item. Returns false if it was not in the group.
		bool Remove(const Disposable& disposable)
		{
			const auto it = std::find(m_disposables.begin(), m_disposables.end(), disposable);
			if (it == m_disposables.end())
			{
				return false;
			}
			Disposable removed = std::move(*it);
			m_disposables.erase(it);
			removed.Dispose();
			return true;
		}

		bool Contains(const Disposable& disposable) const
		{
			return std::find(m_disposables.begin(), m_disposables.end(), disposable) != m_disposables.end();
		}

		void Clear()
		{
			auto disposables = std::exchange(m_disposables, {});
			for (const Disposable& disposable : disposables)
			{
				disposable.Dispose();
			}
		}

		void Dispose() override
		{
			if (m_disposed)
			{
				return;
			}
			m_disposed = true;
			Clear();
		}

	private:
		std::vector<Disposable> m_disposables;
		bool m_disposed = false;
	};

	// A light bag of disposables (R3: DisposableBag). Use it as a member and AddTo(bag).
	//   - C++ difference: the destructor calls Dispose() (RAII).
	class DisposableBag
	{
	public:
		DisposableBag() = default;

		DisposableBag(const DisposableBag&) = delete;
		DisposableBag& operator=(const DisposableBag&) = delete;

		DisposableBag(DisposableBag&& other) noexcept
			: m_disposables{ std::exchange(other.m_disposables, {}) }
			, m_disposed{ std::exchange(other.m_disposed, false) } {}

		DisposableBag& operator=(DisposableBag&& other) noexcept
		{
			if (this != &other)
			{
				Dispose();
				m_disposables = std::exchange(other.m_disposables, {});
				m_disposed = std::exchange(other.m_disposed, false);
			}
			return *this;
		}

		~DisposableBag() { Dispose(); }

		bool IsDisposed() const noexcept { return m_disposed; }
		std::size_t Count() const noexcept { return m_disposables.size(); }

		void Add(Disposable disposable)
		{
			if (disposable.IsEmpty())
			{
				return;
			}
			if (m_disposed)
			{
				disposable.Dispose();
				return;
			}
			m_disposables.push_back(std::move(disposable));
		}

		void Clear()
		{
			auto disposables = std::exchange(m_disposables, {});
			for (const Disposable& disposable : disposables)
			{
				disposable.Dispose();
			}
		}

		void Dispose()
		{
			if (m_disposed)
			{
				return;
			}
			m_disposed = true;
			Clear();
		}

	private:
		std::vector<Disposable> m_disposables;
		bool m_disposed = false;
	};

	inline Disposable Disposable::AddTo(DisposableBag& bag) const
	{
		bag.Add(*this);
		return *this;
	}

	inline Disposable Disposable::AddTo(CompositeDisposable& composite) const
	{
		composite.Add(*this);
		return *this;
	}
}
