#pragma once

#include <optional>

#include "dto/user_dto.hpp"
#include "models/user.hpp"
#include "utils/file.hpp"

namespace internview::repositories::interfaces {

class IUserRepository {
public:
    virtual ~IUserRepository() = default;

    virtual internview::dto::user::ResponseDTO CreateUser(const dto::user::CreateDTO& dto) = 0;

    virtual std::optional<models::User> FindUserById(const boost::uuids::uuid& id) = 0;

    virtual std::optional<models::User> FindUserByLogin(const std::string& login) = 0;

    virtual dto::user::ResponseDTO UpdateUser(const dto::user::UpdateDTO& dto) = 0;

    virtual void DeleteUser(const dto::user::DeleteDTO& dto) = 0;

    virtual void UploadProfilePic(const boost::uuids::uuid& id,
                                  const utils::File& file) = 0;

    virtual std::optional<std::pair<std::string, std::string>> GetProfilePic(
        const boost::uuids::uuid& id) = 0;
};

}  // namespace internview::repositories::interfaces
