#pragma once

#include <memory>
#include <string_view>

#include "models/operation_error.hpp"
#include "repositories/interfaces/application_repository.hpp"
#include "repositories/interfaces/cv_repository.hpp"
#include "repositories/interfaces/vacancy_repository.hpp"
#include "userver/components/component_config.hpp"
#include "userver/components/component_context.hpp"

namespace internview::services {

class ApplicationService {
public:
    ApplicationService(const userver::components::ComponentConfig& config,
                       const userver::components::ComponentContext& component_context);

    ApplicationService(
        std::shared_ptr<repositories::interfaces::IApplicationRepository> applications,
        std::shared_ptr<repositories::interfaces::IVacancyRepository> vacancies,
        std::shared_ptr<repositories::interfaces::ICvRepository> cvs);

    models::Application CreateApplication(const dto::application::CreateDTO& dto) const {
        return application_repository_->CreateApplication(dto);
    }

    std::vector<models::Application> GetInternsApplications(
        const boost::uuids::uuid& intern_id) const {
        return application_repository_->GetInternsApplications(intern_id);
    }

    std::vector<models::Application> GetRecruiterApplications(
        const boost::uuids::uuid& recruiter_id) const {
        return application_repository_->GetRecruiterApplications(recruiter_id);
    }

    std::vector<models::Application> GetVacancyApplications(
        const boost::uuids::uuid& vacancy_id) const {
        return application_repository_->GetVacancyApplications(vacancy_id);
    }

    std::optional<models::Application> FindApplicationById(const boost::uuids::uuid& id) const {
        return application_repository_->FindApplicationById(id);
    }

    models::Application UpdateApplication(const dto::application::UpdateDTO& dto,
                                          const boost::uuids::uuid& user_id,
                                          std::string_view role) const;

    void DeleteApplication(const boost::uuids::uuid& id,
                           const boost::uuids::uuid& intern_id) const {
        return application_repository_->DeleteApplication(id, intern_id);
    }

    bool CheckInternApplied(const boost::uuids::uuid& intern_id,
                            const boost::uuids::uuid& recruiter_id) const {
        return application_repository_->CheckInternApplied(intern_id, recruiter_id);
    }

    boost::uuids::uuid GetInternIdByCv(const boost::uuids::uuid& cv_id,
                                       const boost::uuids::uuid& recruiter_id) const {
        const auto intern_id = application_repository_->FindInternIdByCv(cv_id, recruiter_id);
        if (!intern_id) {
            throw models::OperationError(
                models::ErrorKind::kAccessDenied,
                "This cv does not belongs to your vacancies applications");
        }
        return *intern_id;
    }

private:
    std::shared_ptr<repositories::interfaces::IApplicationRepository> application_repository_;
    std::shared_ptr<repositories::interfaces::IVacancyRepository> vacancy_repository_;
    std::shared_ptr<repositories::interfaces::ICvRepository> cv_repository_;
};

}  // namespace internview::services
