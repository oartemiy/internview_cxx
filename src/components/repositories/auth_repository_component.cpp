#include "auth_repository_component.hpp"

#include "refresh_token_repository_component.hpp"
#include "repositories/postgres/postgres_auth_repository.hpp"
#include "user_repository_component.hpp"
#include "userver/components/component_context.hpp"
#include "userver/storages/postgres/component.hpp"

namespace internview::components {

AuthRepositoryComponent::AuthRepositoryComponent(
    const userver::components::ComponentConfig& config,
    const userver::components::ComponentContext& context)
    : userver::components::ComponentBase(config, context),
      repository_(std::make_shared<repositories::postgres::PostgresAuthRepository>(
          context.FindComponent<userver::components::Postgres>("postgres-db").GetCluster(),
          context.FindComponent<UserRepositoryComponent>().GetPostgresRepository(),
          context.FindComponent<RefreshTokenRepositoryComponent>().GetPostgresRepository())) {}

}  // namespace internview::components
