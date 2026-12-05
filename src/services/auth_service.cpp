#include "auth_service.hpp"

#include <chrono>
#include <stdexcept>
#include <string_view>
#include <userver/storages/secdist/provider_component.hpp>

#include "components/repositories/auth_repository_component.hpp"
#include "components/repositories/refresh_token_repository_component.hpp"
#include "components/repositories/user_repository_component.hpp"
#include "models/operation_error.hpp"
#include "models/user.hpp"
#include "userver/crypto/base64.hpp"
#include "userver/crypto/hash.hpp"
#include "userver/crypto/random.hpp"
#include "userver/formats/json/value.hpp"
#include "userver/utils/boost_uuid7.hpp"
#include "utils/password.hpp"

namespace internview::services {
namespace {

std::string GenerateRefreshToken() {
    return userver::crypto::base64::Base64Encode(userver::crypto::GenerateRandomBlock(32));
}

}  // namespace

AuthService::AuthService([[maybe_unused]] const userver::components::ComponentConfig& config,
                         const userver::components::ComponentContext& component_context)
    : AuthService(component_context
                      .FindComponent<userver::components::DefaultSecdistProvider>(
                          "default-secdist-provider")
                      .Get()
                      .As<userver::formats::json::Value>()["jwt_secret"]
                      .As<std::string>(),
                  component_context.FindComponent<internview::components::RefreshTokenRepositoryComponent>()
                      .GetRepository(),
                  component_context.FindComponent<internview::components::UserRepositoryComponent>()
                      .GetRepository(),
                  component_context.FindComponent<components::AuthRepositoryComponent>()
                      .GetRepository(),
                  component_context.GetTaskProcessor("crypt-task-processor")) {
}

AuthService::AuthService(
    const std::string& jwt_secret,
    std::shared_ptr<repositories::interfaces::IRefreshTokenRepository> refresh_token_repository,
    std::shared_ptr<repositories::interfaces::IUserRepository> user_repository,
    std::shared_ptr<repositories::interfaces::IAuthRepository> auth_repository,
    userver::engine::TaskProcessor& crypto_tp)
    : jwt_service_(jwt_secret),
      refresh_token_repository_(std::move(refresh_token_repository)),
      user_repository_(std::move(user_repository)),
      auth_repository_(std::move(auth_repository)),
      cache_(16, 256),
      crypto_tp_(crypto_tp) {
    // !NOTE:
    cache_.SetMaxLifetime(std::chrono::minutes(30));  // = access_token_lifetime
}

AuthService::AuthResult AuthService::VerifyAccessToken(std::string token) {
    auto [id, role, version] = jwt_service_.VerifyToken(token);
    const auto auth_cache_info = cache_.GetOptionalNoUpdate(id);
    if (auth_cache_info && auth_cache_info->password_version != version) {
        throw models::OperationError(models::ErrorKind::kInvalidAccessToken,
                                     "User has changed password, this access token has expired");
    }
    return {std::move(token), id, std::move(role)};
}

void AuthService::Revoke(const boost::uuids::uuid& user_id) const {
    refresh_token_repository_->RevokeAllUserTokens(user_id);
}

AuthService::NewTokens AuthService::Refresh(const std::string& refresh_token) const {
    auto new_refresh_token = refresh_token_repository_->RefreshToken(refresh_token);
    return {
        .access_token = GenerateAccessToken(new_refresh_token.user_id, new_refresh_token.role,
                                           new_refresh_token.password_version),
        .refresh_token = std::move(new_refresh_token.token),
    };
}

void AuthService::MarkAsChanged(const boost::uuids::uuid& user_id, int password_version,
                                const std::string& role) {
    cache_.Put(user_id, {password_version, role});
}

bool AuthService::VerifyPasswordAsync(const std::string& password,
                                      const std::string& password_hash) const {
    return userver::engine::AsyncNoTracing(crypto_tp_, [&password, &password_hash] {
               return internview::utils::VerifyPassword(password, password_hash);
           }).Get();
}

void AuthService::CheckPassword(const boost::uuids::uuid& user_id,
                                const std::string& password) const {
    const auto user = user_repository_->FindUserById(user_id);
    if (!user) {
        throw models::OperationError(models::ErrorKind::kNotFound,
                                     "User with id: " + boost::uuids::to_string(user_id) + " not found");
    }
    if (!VerifyPasswordAsync(password, user->password_hash)) {
        throw models::OperationError(models::ErrorKind::kIncorrectPassword,
                                     "Password is incorrect");
    }
}

internview::dto::user::ResponseDTO AuthService::Login(const internview::dto::user::LoginDTO& dto) {
    auto user_opt = user_repository_->FindUserByLogin(dto.login);
    if (!user_opt || !VerifyPasswordAsync(dto.password, user_opt->password_hash)) {
        throw models::OperationError(models::ErrorKind::kInvalidCredentials,
                                     "Invalid login or password");
    }
    const auto& user = *user_opt;
    auto refresh_token = GenerateRefreshToken();
    if (!auth_repository_->CreateLoginSession(user, userver::crypto::hash::Sha256(refresh_token))) {
        throw models::OperationError(models::ErrorKind::kInvalidCredentials,
                                     "Invalid login or password");
    }

    auto response = user.ToResponseDTO();
    response.access_token = GenerateAccessToken(user.id, user.role, user.password_version);
    response.refresh_token = std::move(refresh_token);
    return response;
}

void AuthService::ChangePassword(const dto::user::ChangePasswordDTO& dto) {
    const auto user = auth_repository_->FindUserForPasswordChange(dto.id);
    if (!user) {
        throw models::OperationError(models::ErrorKind::kNotFound,
                                     "User with id: " + boost::uuids::to_string(dto.id) + " not found");
    }

    if (!VerifyPasswordAsync(dto.old_password, user->password_hash)) {
        throw models::OperationError(models::ErrorKind::kIncorrectPassword,
                                     "Password is incorrect");
    }

    auto new_password_hash_fut = userver::engine::AsyncNoTracing(
        crypto_tp_, [&dto]() { return internview::utils::HashPassword(dto.new_password); });

    const auto new_password_hash = new_password_hash_fut.Get();
    if (new_password_hash.empty()) {
        throw std::runtime_error("Sodium error");
    }

    const auto new_version = auth_repository_->ChangePasswordAndRevokeTokens(
        dto.id, user->password_version, new_password_hash);
    if (!new_version) {
        throw models::OperationError(models::ErrorKind::kConflict,
                                     "Password state changed. Please retry");
    }

    MarkAsChanged(dto.id, *new_version, user->role);
}

dto::user::ResponseDTO AuthService::Register(const internview::dto::user::RegisterDTO& dto) {
    auto id = userver::utils::generators::GenerateBoostUuidV7();
    auto password_hash_fut = userver::engine::AsyncNoTracing(
        crypto_tp_, [&dto]() { return internview::utils::HashPassword(dto.password); });

    auto password_hash = password_hash_fut.Get();
    if (password_hash.empty()) {
        throw std::runtime_error("Sodium error");
    }
    auto refresh_token = GenerateRefreshToken();
    auto resp_dto = auth_repository_->RegisterUser(
        {id, dto.login, password_hash, dto.name, dto.role, dto.description, dto.profile_pic},
        userver::crypto::hash::Sha256(refresh_token));
    resp_dto.access_token = GenerateAccessToken(id, dto.role, 0);
    resp_dto.refresh_token = std::move(refresh_token);
    return resp_dto;
}

}  // namespace internview::services
