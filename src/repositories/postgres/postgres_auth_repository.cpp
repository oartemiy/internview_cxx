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
