#include "postgres_auth_repository.hpp"

#include <utility>

#include "postgres_refresh_token_repository.hpp"
#include "postgres_user_repository.hpp"
#include "userver/storages/postgres/cluster.hpp"

namespace internview::repositories::postgres {

namespace pg = userver::storages::postgres;

PostgresAuthRepository::PostgresAuthRepository(
    pg::ClusterPtr cluster, std::shared_ptr<PostgresUserRepository> users,
    std::shared_ptr<PostgresRefreshTokenRepository> refresh_tokens)
    : pg_cluster_(std::move(cluster)),
      users_(std::move(users)),
      refresh_tokens_(std::move(refresh_tokens)) {}

std::optional<models::User> PostgresAuthRepository::FindUserForPasswordChange(const boost::uuids::uuid& user_id) {
    return users_->FindUserById(user_id, pg::ClusterHostType::kMaster);
}

bool PostgresAuthRepository::CreateLoginSession(const models::User& verified_user,
                                                const std::string& token_hash) {
    auto trx = pg_cluster_->Begin(pg::Transaction::RW);
    // Serialize token issuance with password changes and refresh rotation.
    const auto current_user = users_->FindUserForUpdate(trx, verified_user.id);
    if (!current_user || current_user->password_version != verified_user.password_version ||
        current_user->login != verified_user.login) {
        trx.Rollback();
        return false;
    }

    refresh_tokens_->Create(trx, verified_user.id, token_hash);
    trx.Commit();
    return true;
}

dto::user::ResponseDTO PostgresAuthRepository::RegisterUser(const dto::user::CreateDTO& dto,
                                                           const std::string& token_hash) {
    auto trx = pg_cluster_->Begin(pg::Transaction::RW);
    auto response = users_->CreateUser(trx, dto);
    refresh_tokens_->Create(trx, dto.id, token_hash);
    trx.Commit();
    return response;
}

std::optional<int> PostgresAuthRepository::ChangePasswordAndRevokeTokens(
    const boost::uuids::uuid& user_id, int expected_version, const std::string& new_hash) {
    auto trx = pg_cluster_->Begin(pg::Transaction::RW);
    const auto new_version = users_->UpdatePasswordHash(trx, user_id, expected_version, new_hash);
    if (!new_version) {
        trx.Rollback();
        return std::nullopt;
    }

    refresh_tokens_->RevokeAllUserTokens(trx, user_id);
    trx.Commit();
    return new_version;
}

}  // namespace internview::repositories::postgres
