#pragma once

#include <optional>
#include <string>

#include "models/user.hpp"

namespace internview::repositories::interfaces {

class IAuthRepository {
public:
    virtual ~IAuthRepository() = default;

    virtual std::optional<models::User> FindUserForPasswordChange(const boost::uuids::uuid& user_id) = 0;

    virtual bool CreateLoginSession(const models::User& verified_user,
                                    const std::string& token_hash) = 0;

    virtual dto::user::ResponseDTO RegisterUser(const dto::user::CreateDTO& dto,
                                               const std::string& token_hash) = 0;

    // Returns the committed password version, or nullopt if the expected version no longer matches.
    virtual std::optional<int> ChangePasswordAndRevokeTokens(
        const boost::uuids::uuid& user_id, int expected_version, const std::string& new_hash) = 0;
};

}  // namespace internview::repositories::interfaces
