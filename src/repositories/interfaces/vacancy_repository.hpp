#pragma once

#include <optional>

#include "dto/vacancy_dto.hpp"
#include "models/vacancy.hpp"

namespace internview::repositories::interfaces {

class IVacancyRepository {
public:
    virtual ~IVacancyRepository() = default;

    virtual internview::models::Vacancy CreateVacancy(const dto::vacancy::CreateDTO& dto) = 0;

    virtual std::vector<internview::models::Vacancy> GetVacancies(
        const dto::vacancy::GetDTO& dto) = 0;

    virtual std::optional<models::Vacancy> FindVacancyById(const boost::uuids::uuid& id) = 0;

    virtual std::vector<internview::models::Vacancy> GetRecruiterVacancies(
        const boost::uuids::uuid& recruiter_id) = 0;

    virtual internview::models::Vacancy UpdateVacancy(const dto::vacancy::UpdateDTO& dto) = 0;

    virtual void DeleteVacancy(const boost::uuids::uuid& id,
                               const boost::uuids::uuid& recruiter_id) = 0;

    virtual internview::models::Vacancy ToggleVacancy(const boost::uuids::uuid& id,
                                                      const boost::uuids::uuid& recruiter_id) = 0;

    virtual std::optional<boost::uuids::uuid> FindRecruiterIdByApplicationId(
        const boost::uuids::uuid& application_id) = 0;
};

}  // namespace internview::repositories::interfaces
