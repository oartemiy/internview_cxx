#include "services/auth_service.hpp"

#include <sodium.h>

#include <memory>
#include <userver/crypto/hash.hpp>
#include <userver/engine/task/current_task.hpp>
#include <userver/utest/utest.hpp>
#include <userver/utils/boost_uuid7.hpp>

#include "unittests/mocks/mock_auth_repository.hpp"
#include "unittests/mocks/mock_refresh_token_repository.hpp"
#include "unittests/mocks/mock_user_repository.hpp"
#include "models/operation_error.hpp"
#include "utils/password.hpp"

namespace {

using internview::mocks::MockAuthRepository;
using internview::mocks::MockRefreshTokenRepository;
using internview::mocks::MockUserRepository;
using internview::models::ErrorKind;
using internview::models::OperationError;
using internview::services::AuthService;
using userver::utils::generators::GenerateBoostUuidV7;

using ::testing::_;
using ::testing::DoAll;
using ::testing::Property;
using ::testing::Return;
using ::testing::SaveArg;
using ::testing::StrictMock;
using ::testing::Throw;
using ::testing::Throws;

internview::models::User MakeUser(const std::string& password, const std::string& role = "intern",
                                  int password_version = 0) {
    internview::models::User user;
    user.id = GenerateBoostUuidV7();
    user.login = "alice";
    user.password_hash = internview::utils::HashPassword(password);
    user.name = "Alice";
    user.role = role;
    user.created_at = std::chrono::system_clock::now();
    user.password_version = password_version;
    return user;
}

class AuthServiceTest : public ::testing::Test {
public:
    static void SetUpTestSuite() {
        ASSERT_GE(sodium_init(), 0);
    }

protected:
    std::shared_ptr<StrictMock<MockUserRepository>> user_repository_ =
        std::make_shared<StrictMock<MockUserRepository>>();
    std::shared_ptr<StrictMock<MockRefreshTokenRepository>> refresh_repository_ =
        std::make_shared<StrictMock<MockRefreshTokenRepository>>();
    std::shared_ptr<StrictMock<MockAuthRepository>> auth_repository_ =
        std::make_shared<StrictMock<MockAuthRepository>>();
    AuthService service_{"unit-test-secret", refresh_repository_, user_repository_, auth_repository_,
                         userver::engine::current_task::GetTaskProcessor()};
};

}  // namespace

// ---------------------------------------------------------------- VerifyAccessToken

UTEST_F(AuthServiceTest, VerifyAccessTokenAcceptsValidToken) {
    const auto user_id = GenerateBoostUuidV7();
    const auto token = service_.GenerateAccessToken(user_id, "recruiter", 2);

    const auto result = service_.VerifyAccessToken(token);

    EXPECT_EQ(result.user_id, user_id);
    EXPECT_EQ(result.role, "recruiter");
    EXPECT_EQ(result.access_token, token);
}

UTEST_F(AuthServiceTest, VerifyAccessTokenRejectsTokenIssuedBeforePasswordChange) {
    const auto user_id = GenerateBoostUuidV7();
    const auto old_token = service_.GenerateAccessToken(user_id, "intern", 0);
    const auto new_token = service_.GenerateAccessToken(user_id, "intern", 1);

    service_.MarkAsChanged(user_id, 1, "intern");

    EXPECT_THAT([&] { service_.VerifyAccessToken(old_token); },
                Throws<OperationError>(Property(&OperationError::GetKind, ErrorKind::kInvalidAccessToken)));
    EXPECT_EQ(service_.VerifyAccessToken(new_token).user_id, user_id);
}

UTEST_F(AuthServiceTest, PasswordChangeOfOneUserDoesNotAffectOthers) {
    const auto alice = GenerateBoostUuidV7();
    const auto bob = GenerateBoostUuidV7();
    const auto bob_token = service_.GenerateAccessToken(bob, "intern", 0);

    service_.MarkAsChanged(alice, 1, "intern");

    EXPECT_EQ(service_.VerifyAccessToken(bob_token).user_id, bob);
}

// ---------------------------------------------------------------- Login

UTEST_F(AuthServiceTest, LoginReturnsTokensAndStoresOnlyRefreshTokenHash) {
    const auto user = MakeUser("secret");
    std::string stored_hash;
    EXPECT_CALL(*user_repository_, FindUserByLogin("alice")).WillOnce(Return(user));
    EXPECT_CALL(*auth_repository_, CreateLoginSession(_, _))
        .WillOnce(DoAll(SaveArg<1>(&stored_hash), Return(true)));

    const auto response = service_.Login({"alice", "secret"});

    EXPECT_EQ(response.id, user.id);
    EXPECT_EQ(response.login, "alice");
    EXPECT_EQ(response.role, "intern");
    ASSERT_TRUE(response.access_token.has_value());
    ASSERT_TRUE(response.refresh_token.has_value());
    EXPECT_EQ(stored_hash, userver::crypto::hash::Sha256(*response.refresh_token));
    EXPECT_NE(stored_hash, *response.refresh_token);
    EXPECT_EQ(service_.VerifyAccessToken(*response.access_token).user_id, user.id);
}

UTEST_F(AuthServiceTest, LoginWithWrongPasswordIssuesNoTokens) {
    EXPECT_CALL(*user_repository_, FindUserByLogin("alice")).WillOnce(Return(MakeUser("secret")));

    EXPECT_THAT([&] { service_.Login({"alice", "wrong"}); },
                Throws<OperationError>(Property(&OperationError::GetKind, ErrorKind::kInvalidCredentials)));
}

UTEST_F(AuthServiceTest, LoginOfUnknownUserLooksLikeWrongPassword) {
    EXPECT_CALL(*user_repository_, FindUserByLogin("ghost"))
        .WillOnce(Return(std::nullopt));

    EXPECT_THAT([&] { service_.Login({"ghost", "secret"}); },
                Throws<OperationError>(Property(&OperationError::GetKind, ErrorKind::kInvalidCredentials)));
}

UTEST_F(AuthServiceTest, LoginTokenCarriesPasswordVersionFromRepository) {
    const auto user = MakeUser("secret", "intern", 5);
    EXPECT_CALL(*user_repository_, FindUserByLogin("alice")).WillOnce(Return(user));
    EXPECT_CALL(*auth_repository_, CreateLoginSession(
                    ::testing::Field(&internview::models::User::password_version, 5), _))
        .WillOnce(Return(true));

    const auto response = service_.Login({"alice", "secret"});
    service_.MarkAsChanged(user.id, 5, "intern");

    EXPECT_NO_THROW(service_.VerifyAccessToken(*response.access_token));
}

UTEST_F(AuthServiceTest, LoginRejectsPasswordThatChangedAfterVerification) {
    const auto user = MakeUser("secret", "intern", 5);
    EXPECT_CALL(*user_repository_, FindUserByLogin("alice")).WillOnce(Return(user));
    EXPECT_CALL(*auth_repository_, CreateLoginSession(
                    ::testing::Field(&internview::models::User::password_version, 5), _))
        .WillOnce(Return(false));

    EXPECT_THAT([&] { service_.Login({"alice", "secret"}); },
                Throws<OperationError>(Property(&OperationError::GetKind, ErrorKind::kInvalidCredentials)));
}

// ---------------------------------------------------------------- Register

UTEST_F(AuthServiceTest, RegisterHashesPasswordAndIssuesTokens) {
    internview::dto::user::CreateDTO created;
    EXPECT_CALL(*auth_repository_, RegisterUser(_, _))
        .WillOnce(DoAll(SaveArg<0>(&created), [](const internview::dto::user::CreateDTO& dto, const std::string&) {
            return internview::dto::user::ResponseDTO{
                dto.id,          dto.login,       dto.name,
                dto.role,        dto.description, dto.profile_pic,
                std::chrono::system_clock::now(), {}, {}};
        }));

    const auto response =
        service_.Register({"alice", "secret", "Alice", "recruiter", "about", std::nullopt});

    EXPECT_EQ(created.login, "alice");
    EXPECT_EQ(created.role, "recruiter");
    EXPECT_NE(created.password_hash, "secret");
    EXPECT_TRUE(internview::utils::VerifyPassword("secret", created.password_hash));
    EXPECT_EQ(response.id, created.id);
    ASSERT_TRUE(response.access_token.has_value());
    ASSERT_TRUE(response.refresh_token.has_value());

    const auto auth = service_.VerifyAccessToken(*response.access_token);
    EXPECT_EQ(auth.user_id, created.id);
    EXPECT_EQ(auth.role, "recruiter");
}

UTEST_F(AuthServiceTest, RegisterWithTakenLoginIssuesNoTokens) {
    EXPECT_CALL(*auth_repository_, RegisterUser(_, _))
        .WillOnce(Throw(OperationError{ErrorKind::kConflict, "taken"}));

    EXPECT_THAT([&] { service_.Register({"alice", "secret", "Alice", "intern", {}, {}}); },
                Throws<OperationError>(Property(&OperationError::GetKind, ErrorKind::kConflict)));
}

// ---------------------------------------------------------------- ChangePassword

UTEST_F(AuthServiceTest, ChangePasswordWithWrongOldPasswordChangesNothing) {
    const auto user = MakeUser("old-secret");
    EXPECT_CALL(*auth_repository_, FindUserForPasswordChange(user.id)).WillOnce(Return(user));

    EXPECT_THAT([&] { service_.ChangePassword({user.id, "wrong", "new-secret"}); },
                Throws<OperationError>(Property(&OperationError::GetKind, ErrorKind::kIncorrectPassword)));
}

// ---------------------------------------------------------------- CheckPassword

UTEST_F(AuthServiceTest, CheckPasswordAcceptsCorrectPassword) {
    const auto user = MakeUser("secret");
    EXPECT_CALL(*user_repository_, FindUserById(user.id)).WillOnce(Return(user));

    EXPECT_NO_THROW(service_.CheckPassword(user.id, "secret"));
}

UTEST_F(AuthServiceTest, CheckPasswordRejectsWrongPassword) {
    const auto user = MakeUser("secret");
    EXPECT_CALL(*user_repository_, FindUserById(user.id)).WillOnce(Return(user));

    EXPECT_THAT([&] { service_.CheckPassword(user.id, "wrong"); },
                Throws<OperationError>(Property(&OperationError::GetKind, ErrorKind::kIncorrectPassword)));
}

UTEST_F(AuthServiceTest, ChangePasswordStoresNewHashRevokesSessionsAndOldAccessTokens) {
    const auto user = MakeUser("old-secret");
    const auto old_token = service_.GenerateAccessToken(user.id, user.role, 0);
    std::string new_hash;
    EXPECT_CALL(*auth_repository_, FindUserForPasswordChange(user.id)).WillOnce(Return(user));
    EXPECT_CALL(*auth_repository_, ChangePasswordAndRevokeTokens(user.id, 0, _))
        .WillOnce(DoAll(SaveArg<2>(&new_hash), Return(std::optional<int>{1})));

    service_.ChangePassword({user.id, "old-secret", "new-secret"});

    EXPECT_TRUE(internview::utils::VerifyPassword("new-secret", new_hash));
    EXPECT_FALSE(internview::utils::VerifyPassword("old-secret", new_hash));
    EXPECT_THAT([&] { service_.VerifyAccessToken(old_token); },
                Throws<OperationError>(Property(&OperationError::GetKind, ErrorKind::kInvalidAccessToken)));
    const auto new_token = service_.GenerateAccessToken(user.id, user.role, 1);
    EXPECT_NO_THROW(service_.VerifyAccessToken(new_token));
}

UTEST_F(AuthServiceTest, ChangePasswordVersionConflictDoesNotUpdateCache) {
    const auto user = MakeUser("old-secret");
    const auto old_token = service_.GenerateAccessToken(user.id, user.role, user.password_version);
    EXPECT_CALL(*auth_repository_, FindUserForPasswordChange(user.id)).WillOnce(Return(user));
    EXPECT_CALL(*auth_repository_, ChangePasswordAndRevokeTokens(user.id, user.password_version, _))
        .WillOnce(Return(std::optional<int>{}));

    EXPECT_THAT([&] { service_.ChangePassword({user.id, "old-secret", "new-secret"}); },
                Throws<OperationError>(Property(&OperationError::GetKind, ErrorKind::kConflict)));
    EXPECT_NO_THROW(service_.VerifyAccessToken(old_token));
}

// ---------------------------------------------------------------- Refresh / Revoke

UTEST_F(AuthServiceTest, RefreshReturnsRotatedRefreshTokenAndNewAccessToken) {
    const auto user = MakeUser("secret", "recruiter", 4);
    EXPECT_CALL(*refresh_repository_, RefreshToken("old-refresh"))
        .WillOnce(Return(internview::repositories::interfaces::IRefreshTokenRepository::NewRefreshToken{
            "new-refresh", user.id, user.role, user.password_version}));

    const auto tokens = service_.Refresh("old-refresh");

    EXPECT_EQ(tokens.refresh_token, "new-refresh");
    EXPECT_NE(tokens.access_token, "new-refresh");
    service_.MarkAsChanged(user.id, 4, user.role);
    EXPECT_NO_THROW({
        const auto auth = service_.VerifyAccessToken(tokens.access_token);
        EXPECT_EQ(auth.user_id, user.id);
        EXPECT_EQ(auth.role, "recruiter");
    });
}

UTEST_F(AuthServiceTest, RefreshWithInvalidTokenPropagatesError) {
    EXPECT_CALL(*refresh_repository_, RefreshToken("bad"))
        .WillOnce(Throw(OperationError{ErrorKind::kInvalidRefreshToken, "bad"}));
    // user_repository_->FindUserById must not be called (StrictMock)

    EXPECT_THAT([&] { service_.Refresh("bad"); },
                Throws<OperationError>(Property(&OperationError::GetKind, ErrorKind::kInvalidRefreshToken)));
}

UTEST_F(AuthServiceTest, RevokeRevokesAllUserTokens) {
    const auto user_id = GenerateBoostUuidV7();
    EXPECT_CALL(*refresh_repository_, RevokeAllUserTokens(user_id));

    service_.Revoke(user_id);
}

UTEST_F(AuthServiceTest, LoginIssuesDistinctRefreshTokens) {
    const auto user = MakeUser("secret");
    std::vector<std::string> hashes;
    EXPECT_CALL(*user_repository_, FindUserByLogin("alice")).WillRepeatedly(Return(user));
    EXPECT_CALL(*auth_repository_, CreateLoginSession(_, _))
        .Times(2)
        .WillRepeatedly([&hashes](const auto&, const std::string& hash) {
            hashes.push_back(hash);
            return true;
        });

    const auto first = service_.Login({"alice", "secret"}).refresh_token.value();
    const auto second = service_.Login({"alice", "secret"}).refresh_token.value();

    EXPECT_NE(first, second);
    EXPECT_GE(first.size(), 40U);  // 32 random bytes in base64
    ASSERT_EQ(hashes.size(), 2U);
    EXPECT_EQ(hashes[0], userver::crypto::hash::Sha256(first));
    EXPECT_EQ(hashes[1], userver::crypto::hash::Sha256(second));
}
