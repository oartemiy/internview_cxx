#pragma once

#include <dto/user_dto.hpp>
#include <memory>
#include <string>
#include <userver/formats/json/serialize.hpp>
#include <userver/formats/json/value_builder.hpp>

#include "services/jwt_service.hpp"
#include "repositories/interfaces/auth_repository.hpp"
#include "repositories/interfaces/refresh_token_repository.hpp"
#include "repositories/interfaces/user_repository.hpp"
#include "userver/cache/expirable_lru_cache.hpp"
#include "userver/components/component_config.hpp"
#include "userver/components/component_context.hpp"

namespace internview::services {

class AuthService {
public:
    struct AuthResult {
        // TODO: remove access_token from AuthResult
        std::string access_token;
        boost::uuids::uuid user_id;
        std::string role;
    };

    struct NewTokens {
        std::string access_token;
        std::string refresh_token;
    };

    AuthService(const userver::components::ComponentConfig& config,
                const userver::components::ComponentContext& component_context);

    // Allows to inject repositories directly (used in unit tests with mocks)
    AuthService(const std::string& jwt_secret,
                std::shared_ptr<repositories::interfaces::IRefreshTokenRepository> refresh_token_repository,
                std::shared_ptr<repositories::interfaces::IUserRepository> user_repository,
                std::shared_ptr<repositories::interfaces::IAuthRepository> auth_repository,
                userver::engine::TaskProcessor& crypto_tp);

    /**
     * @brief Check authoriation
     *
     * @param http_auth_header
     * @return AuthResult
     * @throw userver::server::handlers::Unauthorized
     */
    AuthResult CheckAuthorization(const std::string& http_auth_header);

    /**
     * @brief Generated JWT token
     *
     * @param user_id
     * @param role
     * @return std::string
     */
    std::string GenerateAccessToken(const boost::uuids::uuid& user_id, const std::string& role,
                                    int password_version) const noexcept {
        return jwt_service_.GenerateToken(user_id, role, password_version);
    }

    /**
     * @brief Generates single refresh token
     *
     * @param user_id
     * @return std::string
     */
    std::string GenerateRefreshToken(const boost::uuids::uuid& user_id) const;

    /**
     * @brief Revokes all user's refresh tokens
     *
     * @param user_id
     */
    void Revoke(const boost::uuids::uuid& user_id) const;

    /**
     * @brief Generates new access and refresh tokens
     *
     * @param refresh_token
     * @return NewTokens
     */
    NewTokens Refresh(const std::string& refresh_token) const;

    /**
     * @brief Add user to cache to omit database quiry while last access token alive
     *
     * @param user_id
     * @param password_version
     * @param role
     */
    void MarkAsChanged(const boost::uuids::uuid& user_id, int password_version,
                       const std::string& role);

    /**
     * @brief Verifies password of existing user
     *
     * @param user_id
     * @param password
     * @throws userver::server::handlers::ResourceNotFound
               internview::utils::Forbidden
     */
    void CheckPassword(const boost::uuids::uuid& user_id, const std::string& password) const;

    /**
     * @brief Login User
     *
     * @param dto
     * @return dto::user::ResponseDTO
     * @throws userver::server::handlers::Unauthorized
     */
    internview::dto::user::ResponseDTO Login(const internview::dto::user::LoginDTO& dto);

    /**
     * @brief Change user's password
     *
     * @param dto
     * @throws userver::server::handlers::ResourceNotFound
               internview::utils::Forbidden
     */
    void ChangePassword(const dto::user::ChangePasswordDTO& dto);

    /**
     * @brief Register a User object
     *
     * @param dto
     * @return dto::user::ResponseDTO
     * @throws userver::server::handlers::ConflictError
               std::runtime_error
     */
    dto::user::ResponseDTO Register(const internview::dto::user::RegisterDTO& dto);

private:
    bool VerifyPasswordAsync(const std::string& password, const std::string& password_hash) const;

    struct CacheAuthInfo {
        int password_version;
        std::string role;
    };

    internview::services::JwtService jwt_service_;
    std::shared_ptr<internview::repositories::interfaces::IRefreshTokenRepository> refresh_token_repository_;
    std::shared_ptr<internview::repositories::interfaces::IUserRepository> user_repository_;

    std::shared_ptr<repositories::interfaces::IAuthRepository> auth_repository_;

    userver::cache::ExpirableLruCache<boost::uuids::uuid, CacheAuthInfo> cache_;
    userver::engine::TaskProcessor& crypto_tp_;
};

}  // namespace internview::services
