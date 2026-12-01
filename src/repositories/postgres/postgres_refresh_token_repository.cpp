#include "postgres_refresh_token_repository.hpp"

#include <chrono>
#include <tuple>
#include <utility>
#include <userver/storages/postgres/exceptions.hpp>

#include "models/refresh_token.hpp"
#include "refresh_token_repository_queries/sql_queries.hpp"
#include "userver/components/component_config.hpp"
#include "userver/components/component_context.hpp"
#include "userver/crypto/base64.hpp"
#include "userver/crypto/hash.hpp"
#include "userver/crypto/random.hpp"
#include "userver/formats/json/inline.hpp"
#include "userver/logging/log.hpp"
#include "userver/server/handlers/exceptions.hpp"
#include "userver/storages/postgres/cluster.hpp"
#include "userver/storages/postgres/cluster_types.hpp"
#include "userver/storages/postgres/component.hpp"
#include "userver/storages/postgres/io/chrono.hpp"
#include "userver/storages/postgres/io/row_types.hpp"
#include "userver/utils/boost_uuid7.hpp"

namespace internview::repositories::postgres {

PostgresRefreshTokenRepository::PostgresRefreshTokenRepository(
    const userver::components::ComponentConfig& config,
    const userver::components::ComponentContext& component_context)
    : pg_cluster_(component_context.FindComponent<userver::components::Postgres>("postgres-db")
                      .GetCluster()),
      limit_(config["token-lifetime-seconds"].As<std::chrono::seconds>(std::chrono::days(14))) {
}

void PostgresRefreshTokenRepository::Create(const boost::uuids::uuid& user_id,
                                         const std::string& token_hash) {
    LOG_INFO() << "Refresh token limit: " << limit_;

    boost::uuids::uuid id = userver::utils::generators::GenerateBoostUuidV7();
    auto expires_at =
        userver::storages::postgres::TimePointTz{std::chrono::system_clock::now() + limit_};
    try {
        auto pg_res = pg_cluster_->Execute(
            userver::v3_1::storages::postgres::ClusterHostType::kMaster,
            refresh_token_repository_queries::sql::kCreate, id, user_id, token_hash, expires_at);
    } catch (userver::storages::postgres::ForeignKeyViolation& e) {
        throw userver::server::handlers::ClientError(
            userver::formats::json::MakeObject("message", "User deleted on does not exists"));
    }
}

std::optional<models::RefreshToken> PostgresRefreshTokenRepository::GetByTokenHash(
    const std::string& token_hash) {
    auto pg_res =
        pg_cluster_->Execute(userver::v3_1::storages::postgres::ClusterHostType::kSlave,
                             refresh_token_repository_queries::sql::kGetByTokenHash, token_hash);
    if (pg_res.IsEmpty()) {
        return std::nullopt;
    }
    return pg_res.AsSingleRow<models::RefreshToken>(userver::v3_1::storages::postgres::kRowTag);
}

void PostgresRefreshTokenRepository::Revoke(const boost::uuids::uuid& id) {
    auto pg_res = pg_cluster_->Execute(userver::v3_1::storages::postgres::ClusterHostType::kMaster,
                                       refresh_token_repository_queries::sql::kRevoke, id);
}

void PostgresRefreshTokenRepository::RevokeAllUserTokens(const boost::uuids::uuid& user_id) {
    auto pg_res =
        pg_cluster_->Execute(userver::v3_1::storages::postgres::ClusterHostType::kMaster,
                             refresh_token_repository_queries::sql::kRevokeAllUserTokens, user_id);
}

void PostgresRefreshTokenRepository::RevokeAllUserTokens(
    userver::storages::postgres::Transaction& trx, const boost::uuids::uuid& user_id) {
    trx.Execute(refresh_token_repository_queries::sql::kRevokeAllUserTokens, user_id);
}

void PostgresRefreshTokenRepository::DeleteToken(const boost::uuids::uuid& id) {
    auto pg_res = pg_cluster_->Execute(userver::v3_1::storages::postgres::ClusterHostType::kMaster,
                                       refresh_token_repository_queries::sql::kDelete, id);
}

internview::repositories::interfaces::IRefreshTokenRepository::NewRefreshToken
PostgresRefreshTokenRepository::RefreshToken(const std::string& refresh_token) {
    namespace pg = userver::storages::postgres;
    namespace sql = refresh_token_repository_queries::sql;

    const auto token_hash = userver::crypto::hash::Sha256(refresh_token);
    auto new_token = userver::crypto::base64::Base64Encode(
        userver::crypto::GenerateRandomBlock(32));
    const auto new_token_hash = userver::crypto::hash::Sha256(new_token);

    auto trx = pg_cluster_->Begin(pg::Transaction::RW);
    // Password changes acquire the same user lock before revoking tokens.
    const auto user = trx.Execute(sql::kLockUserByTokenHash, token_hash);
    if (user.IsEmpty()) {
        throw userver::server::handlers::Unauthorized(userver::formats::json::MakeObject(
            "message", "This refresh token does not exists, use login handler to update tokens"));
    }

    auto [user_id, role, password_version] =
        user.AsSingleRow<std::tuple<boost::uuids::uuid, std::string, int>>(pg::kRowTag);
    const auto expires_at = pg::TimePointTz{std::chrono::system_clock::now() + limit_};
    const auto rotated = trx.Execute(sql::kRotate, token_hash, new_token_hash, expires_at);
    if (rotated.IsEmpty()) {
        throw userver::server::handlers::Unauthorized(userver::formats::json::MakeObject(
            "message", "This refresh token is no longer valid, use login handler to update tokens"));
    }

    trx.Commit();
    return {std::move(new_token), user_id, std::move(role), password_version};
}

void PostgresRefreshTokenRepository::ClearExpiredTokens() {
    auto pg_res = pg_cluster_->Execute(userver::v3_1::storages::postgres::ClusterHostType::kMaster,
                                       refresh_token_repository_queries::sql::kClearExpiredTokens);
}

}  // namespace internview::repositories::postgres
