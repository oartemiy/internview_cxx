#pragma once

#include <userver/storages/postgres/cluster.hpp>

#include "dto/user_dto.hpp"
#include "models/user.hpp"
#include "storages/interfaces/file_storage.hpp"
#include "repositories/interfaces/user_repository.hpp"
#include "userver/components/component_config.hpp"
#include "userver/components/component_context.hpp"
#include "utils/file.hpp"

namespace internview::repositories::postgres {

class PostgresUserRepository final : public internview::repositories::interfaces::IUserRepository {
public:
    explicit PostgresUserRepository(const userver::components::ComponentConfig& config,
                                 const userver::components::ComponentContext& component_context);

    ~PostgresUserRepository() override = default;
    PostgresUserRepository(const PostgresUserRepository&) = delete;
    PostgresUserRepository& operator=(const PostgresUserRepository&) = delete;
    PostgresUserRepository(PostgresUserRepository&&) = delete;
    PostgresUserRepository& operator=(PostgresUserRepository&&) = delete;

    /**
     * @brief Creates a User object
     *
     * @param trx
     * @param dto
     * @return dto::user::ResponseDTO
     * @throws models::OperationError
               std::runtime_error
     */
    dto::user::ResponseDTO CreateUser(userver::storages::postgres::Transaction& trx,
                                     const dto::user::CreateDTO& dto);

    std::optional<models::User> FindUserForUpdate(userver::storages::postgres::Transaction& trx,
                                                  const boost::uuids::uuid& id);

    /**
     * @brief Get the User By Id object
     *
     * @param id
     * @return User if found
     */
    std::optional<models::User> FindUserById(const boost::uuids::uuid& id) override;

    /**
     * @brief Get the User object By login
     *
     * @param login
     * @return User if found
     */
    std::optional<models::User> FindUserByLogin(const std::string& login) override;

    std::optional<models::User> FindUserById(const boost::uuids::uuid& id,
                            userver::storages::postgres::ClusterHostType host);

    std::optional<int> UpdatePasswordHash(userver::storages::postgres::Transaction& trx,
                                          const boost::uuids::uuid& id, int expected_version,
                                          const std::string& new_password_hash);

    /**
     * @brief Update the User object
     *
     * @param dto
     * @return dto::user::ResponseDTO
     * @throws models::OperationError
     */
    internview::dto::user::ResponseDTO UpdateUser(
        const internview::dto::user::UpdateDTO& dto) override;

    /**
     * @brief Delete the User object
     *
     * @param dto
     * @throws models::OperationError
     */
    void DeleteUser(const dto::user::DeleteDTO& dto) override;

    /**
     * @brief Uploads and sets new user's profile picture
     *
     * @param id
     * @param description
     * @throws models::OperationError
               std::runtime_error
     */
    void UploadProfilePic(const boost::uuids::uuid& id,
                          const utils::File& file) override;

    /**
     * @brief Get the Profile Pic object
     *
     * @param id
     * @return std::optional<std::pair<std::string, std::string>> 'key, which ends with file
     extension; 'file_data
     * @throws models::OperationError
               std::runtime_error
     */
    std::optional<std::pair<std::string, std::string>> GetProfilePic(
        const boost::uuids::uuid& id) override;

private:
    models::User RequireUserById(const boost::uuids::uuid& id);

    userver::engine::TaskProcessor& crypto_tp_;
    userver::storages::postgres::ClusterPtr pg_cluster_;
    std::shared_ptr<internview::storages::interfaces::IFileStorage> img_storage_;
};
}  // namespace internview::repositories::postgres
