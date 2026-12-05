#include "postgres_cv_repository.hpp"

#include "components/storages/pdf_storage_component.hpp"
#include "cv_repository_queries/sql_queries.hpp"
#include "models/operation_error.hpp"
#include "userver/storages/postgres/cluster.hpp"
#include "userver/storages/postgres/component.hpp"
#include "userver/utils/boost_uuid7.hpp"
#include "utils/file.hpp"

namespace internview::repositories::postgres {

PostgresCvRepository::PostgresCvRepository(
    [[maybe_unused]] const userver::components::ComponentConfig& config,
    const userver::components::ComponentContext& component_context)
    : pg_cluster_(component_context.FindComponent<userver::components::Postgres>("postgres-db")
                      .GetCluster()),
      pdf_storage_(component_context.FindComponent<internview::components::PdfStorageComponent>()
                       .GetStorage()) {
}

dto::cv::ResponseDTO PostgresCvRepository::CreateCv(const dto::cv::CreateDTO& dto) {
    auto id = userver::utils::generators::GenerateBoostUuidV7();
    try {
        auto pg_res = pg_cluster_->Execute(userver::storages::postgres::ClusterHostType::kMaster,
                                           cv_repository_queries::sql::kCreateCv, id, dto.user_id,
                                           dto.title, dto.description, dto.cv_pdf);
        auto created_at = pg_res[0][0].As<std::chrono::system_clock::time_point>();
        dto::cv::ResponseDTO resp_dto = {id,         dto.user_id, dto.title, dto.description,
                                         dto.cv_pdf, created_at,  created_at};
        return resp_dto;
    } catch (userver::storages::postgres::UniqueViolation& e) {
        throw models::OperationError(models::ErrorKind::kConflict,
                                     "Title: " + dto.title + " has already taken, rename cv");
    } catch (userver::storages::postgres::ForeignKeyViolation& e) {
        throw models::OperationError(models::ErrorKind::kConflict,
                                     "This intern does not exists. Check authrization");
    }
}

std::vector<models::CV> PostgresCvRepository::GetUserCvs(const boost::uuids::uuid& user_id) {
    try {
        auto pg_res = pg_cluster_->Execute(userver::storages::postgres::ClusterHostType::kSlave,
                                           cv_repository_queries::sql::kGetCvs, user_id);
        std::vector<models::CV> res_vec;
        res_vec.reserve(pg_res.Size());
        for (const auto& row : pg_res) {
            res_vec.push_back(row.As<models::CV>(userver::storages::postgres::kRowTag));
        }
        return res_vec;
    } catch (userver::storages::postgres::ForeignKeyViolation& e) {
        throw models::OperationError(models::ErrorKind::kNotFound, "This user does not exists");
    }
}

models::CV PostgresCvRepository::RequireCvById(const boost::uuids::uuid& id,
                                        const boost::uuids::uuid& user_id) {
    auto cv = FindCvById(id, user_id);
    if (!cv) {
        // NOTE: the same answer for "does not exist" and "belongs to another user"
        throw models::OperationError(models::ErrorKind::kNotFound,
                                     "Cv with id: " + boost::uuids::to_string(id) + " not found");
    }
    return std::move(*cv);
}

std::optional<models::CV> PostgresCvRepository::FindCvById(
    const boost::uuids::uuid& id, const boost::uuids::uuid& user_id) {
    const auto result = pg_cluster_->Execute(userver::storages::postgres::ClusterHostType::kSlave,
                                             cv_repository_queries::sql::kGetCvById, id, user_id);
    return result.AsOptionalSingleRow<models::CV>(userver::storages::postgres::kRowTag);
}

dto::cv::ResponseDTO PostgresCvRepository::UpdateCv(const internview::dto::cv::UpdateDTO& dto) {
    if (!dto.has_cv_pdf_in_request && !dto.has_description_in_request &&
        !dto.has_title_in_request) {
        throw models::OperationError(models::ErrorKind::kInvalidInput,
                                     "Empty request data body. Nothing to update");
    }
    namespace pg = userver::storages::postgres;
    auto trx = pg_cluster_->Begin(pg::Transaction::RW);
    const auto result = trx.Execute(cv_repository_queries::sql::kGetCvForUpdate, dto.id, dto.user_id);
    if (result.IsEmpty()) {
        throw models::OperationError(models::ErrorKind::kNotFound,
                                     "Cv with id: " + boost::uuids::to_string(dto.id) + " not found");
    }
    auto model = result.AsSingleRow<models::CV>(pg::kRowTag);
    auto old_cv_pdf = model.cv_pdf;
    int count_changes = 0;

    if (dto.has_title_in_request && model.title != dto.title) {
        model.title = dto.title;
        ++count_changes;
    }
    if (dto.has_description_in_request && model.description != dto.description) {
        model.description = dto.description;
        ++count_changes;
    }
    if (dto.has_cv_pdf_in_request && model.cv_pdf != dto.cv_pdf) {
        model.cv_pdf = dto.cv_pdf;
        ++count_changes;
    }
    if (count_changes == 0) {
        throw models::OperationError(models::ErrorKind::kInvalidInput, "Nothing to update");
    }
    if (model.title.empty()) {
        throw models::OperationError(models::ErrorKind::kInvalidInput, "Title must not be empty");
    }

    try {
        auto pg_res = trx.Execute(cv_repository_queries::sql::kUpdateCv, dto.id, model.title,
                                  model.description, model.cv_pdf);
        auto updated_at = pg_res[0][0].As<std::chrono::system_clock::time_point>();
        trx.Commit();
        if (old_cv_pdf != std::nullopt && model.cv_pdf == std::nullopt) {
            pdf_storage_->Delete(*old_cv_pdf);
        }
        return {dto.id,       dto.user_id,      model.title, model.description,
                model.cv_pdf, model.created_at, updated_at};
    } catch (userver::storages::postgres::UniqueViolation& e) {
        throw models::OperationError(models::ErrorKind::kConflict,
                                     "Cv may not exists or title has already taken in user's cvs");
    } catch (userver::storages::postgres::ForeignKeyViolation& e) {
        throw models::OperationError(models::ErrorKind::kConflict,
                                     "This intern does not exists. Check authrization");
    }
}

void PostgresCvRepository::DeleteCv(const boost::uuids::uuid& id, const boost::uuids::uuid& user_id) {
    auto cv_model = RequireCvById(id, user_id);

    auto pg_res = pg_cluster_->Execute(userver::storages::postgres::ClusterHostType::kMaster,
                                       cv_repository_queries::sql::kDeleteCv, id, user_id);
    if (pg_res.IsEmpty()) {
        throw models::OperationError(models::ErrorKind::kNotFound, "Invalid id or user_id");
    }
    if (cv_model.cv_pdf != std::nullopt) {
        pdf_storage_->Delete(*cv_model.cv_pdf);
    }
}

void PostgresCvRepository::UploadCvPdf(const boost::uuids::uuid& id, const boost::uuids::uuid& user_id,
                                    const utils::File& file) {

    auto cv_model = RequireCvById(id, user_id);

    if (cv_model.cv_pdf != std::nullopt) {
        pdf_storage_->Delete(*cv_model.cv_pdf);
    }
    auto key = pdf_storage_->Save(file);

    UpdateCv({false, false, true, id, user_id, "", std::nullopt, std::move(key)});
}

std::optional<std::pair<std::string, std::string>> PostgresCvRepository::GetCvPdf(
    const boost::uuids::uuid& id, const boost::uuids::uuid& user_id) {
    auto cv_model = RequireCvById(id, user_id);
    if (!cv_model.cv_pdf) {
        return std::nullopt;
    }
    const auto& pdf = cv_model.cv_pdf;
    try {
        auto file = pdf_storage_->Load(*pdf);
        std::pair<std::string, std::string> res{*pdf, std::move(file)};
        return res;
    } catch (std::runtime_error& e) {
        return std::nullopt;
    }
}

}  // namespace internview::repositories::postgres
