#include "postgres_user_repository.hpp"

#include <sodium.h>

#include <cctype>
#include <optional>
#include <stdexcept>
#include <string>

#include "components/storages/img_storage_component.hpp"
#include "dto/user_dto.hpp"
#include "models/operation_error.hpp"
#include "models/user.hpp"
#include "user_repository_queries/sql_queries.hpp"
#include "userver/engine/async.hpp"
#include "userver/storages/postgres/cluster_types.hpp"
#include "userver/storages/postgres/component.hpp"
#include "userver/storages/postgres/exceptions.hpp"
#include "userver/storages/postgres/io/row_types.hpp"
#include "utils/password.hpp"

namespace internview::repositories::postgres {

PostgresUserRepository::PostgresUserRepository(
    [[maybe_unused]] const userver::components::ComponentConfig& config,
    const userver::components::ComponentContext& component_context)
    : crypto_tp_(component_context.GetTaskProcessor("crypt-task-processor")),
      pg_cluster_(component_context.FindComponent<userver::components::Postgres>("postgres-db")
                      .GetCluster()),
      img_storage_(component_context.FindComponent<internview::components::ImgStorageComponent>()
                       .GetStorage()) {
    // !NOTE: For password verifing and hashing
    if (sodium_init() < 0) {  // 1 means "already initialized"
        throw std::runtime_error{"Sodium init error"};
    }
}

internview::dto::user::ResponseDTO PostgresUserRepository::CreateUser(
    userver::storages::postgres::Transaction& trx, const dto::user::CreateDTO& dto) {
    try {
        auto pg_res = trx.Execute(user_repository_queries::sql::kCreateUser, dto.id, dto.login,
                                  dto.password_hash, dto.name, dto.role, dto.description, dto.profile_pic);

        return dto::user::ResponseDTO{dto.id,
                                      dto.login,
                                      dto.name,
                                      dto.role,
                                      dto.description,
                                      dto.profile_pic,
                                      pg_res[0][0].As<std::chrono::system_clock::time_point>(),
                                      {},
                                      {}};
    } catch (userver::storages::postgres::UniqueViolation& e) {
        throw models::OperationError(models::ErrorKind::kConflict,
                                     "Login: " + dto.login + " is taken. Try another one");
    }
}

std::optional<models::User> PostgresUserRepository::FindUserById(const boost::uuids::uuid& id) {
    return FindUserById(id, userver::storages::postgres::ClusterHostType::kSlave);
}

std::optional<models::User> PostgresUserRepository::FindUserById(
    const boost::uuids::uuid& id, userver::storages::postgres::ClusterHostType host) {
    const auto result = pg_cluster_->Execute(host, user_repository_queries::sql::kGetUserById, id);
    return result.AsOptionalSingleRow<models::User>(userver::storages::postgres::kRowTag);
}

std::optional<models::User> PostgresUserRepository::FindUserForUpdate(
    userver::storages::postgres::Transaction& trx, const boost::uuids::uuid& id) {
    const auto result = trx.Execute(user_repository_queries::sql::kGetUserForUpdate, id);
    return result.AsOptionalSingleRow<models::User>(userver::storages::postgres::kRowTag);
}

models::User PostgresUserRepository::RequireUserById(const boost::uuids::uuid& id) {
    auto user = FindUserById(id);
    if (!user) {
        throw models::OperationError(models::ErrorKind::kNotFound,
                                     "User with id: " + boost::uuids::to_string(id) + " not found");
    }
    return std::move(*user);
}

std::optional<models::User> PostgresUserRepository::FindUserByLogin(const std::string& login) {
    const auto result = pg_cluster_->Execute(userver::storages::postgres::ClusterHostType::kMaster,
                                            user_repository_queries::sql::kGetUserByLogin, login);
    return result.AsOptionalSingleRow<models::User>(userver::storages::postgres::kRowTag);
}

std::optional<int> PostgresUserRepository::UpdatePasswordHash(
    userver::storages::postgres::Transaction& trx, const boost::uuids::uuid& id,
    int expected_version, const std::string& new_password_hash) {
    const auto result = trx.Execute(user_repository_queries::sql::kChangeUserPassword,
                                    id, new_password_hash, expected_version);
    return result.AsOptionalSingleRow<int>();
}

dto::user::ResponseDTO PostgresUserRepository::UpdateUser(
    const internview::dto::user::UpdateDTO& dto) {
    if (!dto.has_description_in_request && !dto.has_login_in_request && !dto.has_name_in_request &&
        !dto.has_profile_pic_in_request) {
        throw models::OperationError(models::ErrorKind::kInvalidInput,
                                     "Empty request data body. Nothing to update");
    }
    auto trx = pg_cluster_->Begin(userver::storages::postgres::Transaction::RW);
    auto user = FindUserForUpdate(trx, dto.id);
    if (!user) {
        throw models::OperationError(models::ErrorKind::kNotFound,
                                     "User with id: " + boost::uuids::to_string(dto.id) + " not found");
    }
    auto& model = *user;
    auto old_profile_pic = model.profile_pic;
    int count_changes = 0;
    if (dto.has_login_in_request && model.login != dto.login) {
        model.login = dto.login;
        ++count_changes;
    }
    if (dto.has_name_in_request && model.name != dto.name) {
        model.name = dto.name;
        ++count_changes;
    }
    if (dto.has_description_in_request && model.description != dto.description) {
        model.description = dto.description;
        ++count_changes;
    }
    if (dto.has_profile_pic_in_request && model.profile_pic != dto.profile_pic) {
        model.profile_pic = dto.profile_pic;
        ++count_changes;
    }
    if (count_changes == 0) {
        throw models::OperationError(models::ErrorKind::kInvalidInput, "Nothing to update");
    }
    try {
        trx.Execute(user_repository_queries::sql::kUpdateUser, model.login, model.name,
                    model.description, model.profile_pic, dto.id);
        trx.Commit();
        if (old_profile_pic != std::nullopt && model.profile_pic == std::nullopt) {
            img_storage_->Delete(*old_profile_pic);
        }
        return model.ToResponseDTO();
    } catch (userver::storages::postgres::UniqueViolation& e) {
        throw models::OperationError(models::ErrorKind::kConflict,
                                     "Login: " + model.login + " has already taken");
    }
}

void PostgresUserRepository::DeleteUser(const internview::dto::user::DeleteDTO& dto) {
    auto user = RequireUserById(dto.id);

    auto verify_res_fut = userver::engine::AsyncNoTracing(crypto_tp_, [&dto, &user] {
        return internview::utils::VerifyPassword(dto.password, user.password_hash);
    });

    auto verify_res = verify_res_fut.Get();
    if (!verify_res) {
        throw models::OperationError(models::ErrorKind::kIncorrectPassword,
                                     "Password is incorrect");
    }

    auto res = pg_cluster_->Execute(userver::storages::postgres::ClusterHostType::kMaster,
                                    user_repository_queries::sql::kDeleteUser, dto.id);
    if (res.IsEmpty()) {
        throw models::OperationError(models::ErrorKind::kNotFound,
                                     "User with login: " + dto.login + " not found");
    }
    if (user.profile_pic != std::nullopt) {
        img_storage_->Delete(*user.profile_pic);
    }
}

void PostgresUserRepository::UploadProfilePic(const boost::uuids::uuid& id,
                                           const utils::File& file_arg) {

    auto user = RequireUserById(id);
    if (user.profile_pic != std::nullopt) {
        img_storage_->Delete(*user.profile_pic);
    }
    auto key = img_storage_->Save(file_arg);
    auto update_dto =
        dto::user::UpdateDTO{false, false, false, true, id, "", "", std::nullopt, std::move(key)};
    auto res = UpdateUser(update_dto);
}

std::optional<std::pair<std::string, std::string>> PostgresUserRepository::GetProfilePic(
    const boost::uuids::uuid& id) {

    auto user = RequireUserById(id);

    const auto& pic = user.profile_pic;
    if (!pic) {
        return std::nullopt;
    }
    try {
        // TODO: impl later
        auto file = img_storage_->Load(*pic);
        std::pair<std::string, std::string> res{*pic, std::move(file)};
        return res;
    } catch (std::runtime_error& e) {
        return std::nullopt;
    }
}

}  // namespace internview::repositories::postgres
