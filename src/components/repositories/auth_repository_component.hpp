#pragma once

#include <memory>
#include <string_view>

#include "repositories/interfaces/auth_repository.hpp"
#include "userver/components/component_base.hpp"

namespace internview::components {

class AuthRepositoryComponent final : public userver::components::ComponentBase {
public:
    static constexpr std::string_view kName = "auth-repository";

    AuthRepositoryComponent(const userver::components::ComponentConfig& config,
                            const userver::components::ComponentContext& context);

    std::shared_ptr<repositories::interfaces::IAuthRepository> GetRepository() const {
        return repository_;
    }

private:
    std::shared_ptr<repositories::interfaces::IAuthRepository> repository_;
};

}  // namespace internview::components
