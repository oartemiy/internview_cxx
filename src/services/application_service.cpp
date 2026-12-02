#include "application_service.hpp"

#include <boost/uuid/uuid_io.hpp>
#include <utility>

#include "components/repositories/application_repository_component.hpp"
#include "components/repositories/cv_repository_component.hpp"
#include "components/repositories/vacancy_repository_component.hpp"
#include "models/operation_error.hpp"

namespace internview::services {

ApplicationService::ApplicationService(const userver::components::ComponentConfig&,
                                       const userver::components::ComponentContext& context)
    : ApplicationService(
          context.FindComponent<components::ApplicationRepositoryComponent>().GetRepository(),
          context.FindComponent<components::VacancyRepositoryComponent>().GetRepository(),
          context.FindComponent<components::CvRepositoryComponent>().GetRepository()) {}

ApplicationService::ApplicationService(
    std::shared_ptr<repositories::interfaces::IApplicationRepository> applications,
    std::shared_ptr<repositories::interfaces::IVacancyRepository> vacancies,
    std::shared_ptr<repositories::interfaces::ICvRepository> cvs)
    : application_repository_(std::move(applications)),
      vacancy_repository_(std::move(vacancies)),
      cv_repository_(std::move(cvs)) {}

models::Application ApplicationService::UpdateApplication(
    const dto::application::UpdateDTO& dto, const boost::uuids::uuid& user_id,
    std::string_view role) const {
    const bool edits_intern_fields =
        dto.has_cover_letter_in_request_json || dto.has_cv_id_in_request_json;

    if (role == "intern") {
        const auto application = application_repository_->FindApplicationById(dto.id);
        if (!application) {
            throw models::OperationError(models::ErrorKind::kNotFound, "This application does not exists");
        }
        if (application->intern_id != user_id) {
            throw models::OperationError(models::ErrorKind::kAccessDenied, "This application does not belongs to you");
        }
        if (!edits_intern_fields || dto.has_status_in_request_json) {
            throw models::OperationError(models::ErrorKind::kInvalidInput, "Invalid intern request_json");
        }
        if (dto.has_cv_id_in_request_json && !cv_repository_->FindCvById(dto.cv_id, user_id)) {
            throw models::OperationError(models::ErrorKind::kNotFound,
                        "Cv with id: " + boost::uuids::to_string(dto.cv_id) + " not found");
        }
    } else if (role == "recruiter") {
        const auto recruiter_id = vacancy_repository_->FindRecruiterIdByApplicationId(dto.id);
        if (!recruiter_id) {
            throw models::OperationError(models::ErrorKind::kNotFound, "This application does not exists");
        }
        if (*recruiter_id != user_id) {
            throw models::OperationError(models::ErrorKind::kAccessDenied, "This application does not belongs to your vacancy");
        }
        if (!dto.has_status_in_request_json || edits_intern_fields) {
            throw models::OperationError(models::ErrorKind::kInvalidInput, "Invalid recruiter request_json");
        }
    } else {
        throw models::OperationError(models::ErrorKind::kAccessDenied, "This role cannot update applications");
    }

    return application_repository_->UpdateApplication(dto);
}

}  // namespace internview::services
