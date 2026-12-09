#pragma once

#include <GL/glew.h>

#include <cstddef>
#include <memory>
#include <optional>
#include <vector>

#include "container/byte_stream.hpp"
#include "graphics/opengl/gpu_resource.hpp"

namespace spk
{
	class RenderContext;

	class BufferGPUResource : public GPUResource
	{
	protected:
		class Instance;

	public:
		enum class Usage
		{
			StaticDraw,
			DynamicDraw,
			StreamDraw
		};

	public:
		class State : public GPUResource::State
		{
		private:
			std::optional<ByteStream> _buffer;
			Usage _usage = Usage::StaticDraw;

			[[nodiscard]] Kind _kind() const noexcept override;
			void _allocate(GPUResource::Instance &instance) const;

		protected:
			[[nodiscard]] std::unique_ptr<GPUResource::State> _clone() const override = 0;
			[[nodiscard]] virtual GLenum _target() const noexcept = 0;
			virtual void _validateBuffer(const ByteStream &) const
			{
			}
			[[nodiscard]] std::unique_ptr<GPUResource::Instance> _create(RenderContext &context) const override;
			void _synchronize(GPUResource::Instance &instance, RenderContext &context) const override;
			void _bind(GPUResource::Instance &instance, RenderContext &context) const override;

		public:
			[[nodiscard]] Usage usage() const noexcept
			{
				return _usage;
			}
			[[nodiscard]] std::size_t size() const noexcept
			{
				return _buffer ? _buffer->size() : 0;
			}

			[[nodiscard]] const ByteStream *buffer() const noexcept
			{
				return _buffer ? &*_buffer : nullptr;
			}

			friend class BufferGPUResource;
		};

	protected:
		[[nodiscard]] static GLenum _openGLUsage(Usage usage) noexcept;
		[[nodiscard]] static std::size_t _nextCapacity(std::size_t required);
		[[nodiscard]] static GLuint _identifier(GPUResource::Instance &instance) noexcept;

		explicit BufferGPUResource(std::shared_ptr<State> state) :
			GPUResource(std::move(state))
		{
		}

		[[nodiscard]] const std::byte *_data() const;

	public:
		void bind(ByteStream buffer);
		void unbind();
		[[nodiscard]] const ByteStream *buffer() const noexcept;
		void setUsage(Usage usage);
		[[nodiscard]] Usage usage() const noexcept;
		[[nodiscard]] std::size_t size() const noexcept;
		std::vector<std::byte> retrieve(RenderContext &context) const;
	};
}
