#pragma once

#include <memory>

#include "repositories/interfaces/auth_repository.hpp"
#include "userver/storages/postgres/postgres_fwd.hpp"

namespace internview::repositories::postgres {

class PostgresUserRepository;
class PostgresRefreshTokenRepository;

class PostgresAuthRepository final : public interfaces::IAuthRepository {
public:
    PostgresAuthRepository(userver::storages::postgres::ClusterPtr cluster,
                           std::shared_ptr<PostgresUserRepository> users,
                           std::shared_ptr<PostgresRefreshTokenRepository> refresh_tokens);

    std::optional<models::User> FindUserForPasswordChange(const boost::uuids::uuid& user_id) override;

    bool CreateLoginSession(const models::User& verified_user, const std::string& token_hash) override;

    dto::user::ResponseDTO RegisterUser(const dto::user::CreateDTO& dto,
                                       const std::string& token_hash) override;

    std::optional<int> ChangePasswordAndRevokeTokens(
        const boost::uuids::uuid& user_id, int expected_version,
        const std::string& new_hash) override;

private:
    userver::storages::postgres::ClusterPtr pg_cluster_;
    std::shared_ptr<PostgresUserRepository> users_;
    std::shared_ptr<PostgresRefreshTokenRepository> refresh_tokens_;
};

}  // namespace internview::repositories::postgres
