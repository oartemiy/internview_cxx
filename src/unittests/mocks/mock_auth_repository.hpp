#pragma once

#include <gmock/gmock.h>

#include "repositories/interfaces/auth_repository.hpp"

namespace internview::mocks {

class MockAuthRepository : public repositories::interfaces::IAuthRepository {
public:
    MOCK_METHOD(std::optional<models::User>, FindUserForPasswordChange, (const boost::uuids::uuid&), (override));
    MOCK_METHOD(std::optional<int>, ChangePasswordAndRevokeTokens,
                (const boost::uuids::uuid&, int, const std::string&), (override));
};

}  // namespace internview::mocks
