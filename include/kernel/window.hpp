#pragma once

#include <cstdint>
#include <exception>
#include <memory>
#include <string>

#include "core/math/rect2d.hpp"
#include "core/math/vector2.hpp"
#include "kernel/window_types.hpp"

namespace spk::Kernel
{
	class Window final
	{
	public:
		using MessageHandler = Event::Handler;

		struct CreationInfo
		{
			std::string title;
			int x = 0;
			int y = 0;
			std::uint32_t width = 1280;
			std::uint32_t height = 720;
			bool visible = true;
			MessageHandler messageHandler;
		};

		class Class final
		{
			friend class Window;

		private:
			struct Impl;
			std::unique_ptr<Impl> _impl;

		public:
			explicit Class(std::string identifier);
			Class(const Class &) = delete;
			Class(Class &&) = delete;
			~Class();

			Class &operator=(const Class &) = delete;
			Class &operator=(Class &&) = delete;
		};

	private:
		struct Impl;
		std::unique_ptr<Impl> _impl;

	public:
		Window();
		Window(const Window &) = delete;
		Window(Window &&) = delete;
		~Window();

		Window &operator=(const Window &) = delete;
		Window &operator=(Window &&) = delete;

		void create(const Class &windowClass, const CreationInfo &info);
		void destroy();
		[[nodiscard]] bool consumeClosureRequest() noexcept;
		[[nodiscard]] std::uintptr_t nativeHandle() const noexcept;
		void rethrowPendingException();
		void setCursorPosition(const spk::Vector2Int &position) const;

		[[nodiscard]] spk::Rect2D geometry() const;
	};
}
