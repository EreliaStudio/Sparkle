#pragma once

#include <string>
#include <vector>

#include "engine/shadow_data/mesh_filter.hpp"
#include "engine/ecs3d/component3d.hpp"
#include "engine/ecs/registry.hpp"

namespace spk::ShadowMap
{
	enum class Mode
	{
		None,
		Static,
		Dynamic
	};

	class Contributor final : public Component3D,
							  public Registry<Contributor, Simulation *>::Object
	{
	public:
		using Layers = std::vector<std::string>;
		using OnEditionContractProvider = ContractProvider<const Contributor &>;
		using OnEditionCallback = OnEditionContractProvider::callback_type;
		using OnEditionContract = OnEditionContractProvider::Contract;

	private:
		MeshFilter _meshFilter;
		Mode _shadowMode = Mode::None;
		OnEditionContractProvider _onEditionContractProvider;
		MeshFilter::OnEditionContract _meshFilterEditionContract;

		void _notifyEdition();

	public:
		explicit Contributor(
			const std::string &name = "Shadow contributor",
			Entity3D *owner = nullptr);

		[[nodiscard]] MeshFilter &meshFilter() noexcept;
		[[nodiscard]] const MeshFilter &meshFilter() const noexcept;
		[[nodiscard]] Mode shadowMode() const noexcept;
		void setShadowMode(Mode mode);
		[[nodiscard]] const Layers &layers() const noexcept;
		[[nodiscard]] CategoryMask effectiveLayerMask() const noexcept;
		[[nodiscard]] OnEditionContract subscribeToEdition(OnEditionCallback callback);

		// Convenience forwarding: every successful call generates one notification.
		void bind(const spk::Geometry::Mesh &mesh);
		void bind(const spk::Geometry::Mesh &mesh, const Matrix4x4 &baseTransform);
		void bind(const MeshFilter::Collection &instances);
		void bind(const MeshFilter::Collection &instances, const Matrix4x4 &baseTransform);
		void unbind();
	};
}
