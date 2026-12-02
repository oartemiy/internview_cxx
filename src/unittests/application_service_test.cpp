#include "services/application_service.hpp"

#include <userver/utest/utest.hpp>
#include <userver/utils/boost_uuid7.hpp>

#include "models/application_update_error.hpp"
#include "unittests/mocks/mock_application_repository.hpp"
#include "unittests/mocks/mock_cv_repository.hpp"
#include "unittests/mocks/mock_vacancy_repository.hpp"

namespace {

using internview::models::Application;
using internview::models::ApplicationUpdateError;
using internview::models::CV;
using internview::services::ApplicationService;
using userver::utils::generators::GenerateBoostUuidV7;

using ::testing::_;
using ::testing::Return;
using ::testing::StrictMock;

class ApplicationServiceTest : public ::testing::Test {
protected:
    std::shared_ptr<StrictMock<internview::mocks::MockApplicationRepository>> applications_ =
        std::make_shared<StrictMock<internview::mocks::MockApplicationRepository>>();
    std::shared_ptr<StrictMock<internview::mocks::MockVacancyRepository>> vacancies_ =
        std::make_shared<StrictMock<internview::mocks::MockVacancyRepository>>();
    std::shared_ptr<StrictMock<internview::mocks::MockCvRepository>> cvs_ =
        std::make_shared<StrictMock<internview::mocks::MockCvRepository>>();
    ApplicationService service_{applications_, vacancies_, cvs_};
};

}  // namespace

UTEST_F(ApplicationServiceTest, InternCanSwitchToAnOwnedCv) {
    Application application{};
    application.id = GenerateBoostUuidV7();
    application.intern_id = GenerateBoostUuidV7();

    internview::dto::application::UpdateDTO dto{};
    dto.id = application.id;
    dto.has_cv_id_in_request_json = true;
    dto.cv_id = GenerateBoostUuidV7();

    CV cv{};
    cv.id = dto.cv_id;
    EXPECT_CALL(*applications_, FindApplicationById(dto.id))
        .WillOnce(Return(std::optional{application}));
    EXPECT_CALL(*cvs_, FindCvById(dto.cv_id, application.intern_id))
        .WillOnce(Return(std::optional{cv}));
    application.cv_id = dto.cv_id;
    EXPECT_CALL(*applications_, UpdateApplication(_)).WillOnce(Return(application));

    EXPECT_EQ(service_.UpdateApplication(dto, application.intern_id, "intern").cv_id, dto.cv_id);
}

UTEST_F(ApplicationServiceTest, InternCannotEditStatus) {
    Application application{};
    application.intern_id = GenerateBoostUuidV7();

    internview::dto::application::UpdateDTO dto{};
    dto.id = GenerateBoostUuidV7();
    dto.has_status_in_request_json = true;
    dto.status = "approved";

    EXPECT_CALL(*applications_, FindApplicationById(dto.id))
        .WillOnce(Return(std::optional{application}));

    EXPECT_THROW(service_.UpdateApplication(dto, application.intern_id, "intern"),
                 ApplicationUpdateError);
}

UTEST_F(ApplicationServiceTest, RecruiterCanEditStatusForOwnVacancy) {
    const auto recruiter = GenerateBoostUuidV7();

    internview::dto::application::UpdateDTO dto{};
    dto.id = GenerateBoostUuidV7();
    dto.has_status_in_request_json = true;
    dto.status = "approved";

    Application application{};
    application.status = dto.status;
    EXPECT_CALL(*vacancies_, FindRecruiterIdByApplicationId(dto.id))
        .WillOnce(Return(std::optional{recruiter}));
    EXPECT_CALL(*applications_, UpdateApplication(_)).WillOnce(Return(application));

    EXPECT_EQ(service_.UpdateApplication(dto, recruiter, "recruiter").status, dto.status);
}

UTEST_F(ApplicationServiceTest, RecruiterCannotEditLetterForOwnVacancy) {
    const auto recruiter = GenerateBoostUuidV7();

    internview::dto::application::UpdateDTO dto{};
    dto.id = GenerateBoostUuidV7();
    dto.has_cover_letter_in_request_json = true;
    dto.cover_letter = "edited";

    EXPECT_CALL(*vacancies_, FindRecruiterIdByApplicationId(dto.id))
        .WillOnce(Return(std::optional{recruiter}));

    EXPECT_THROW(service_.UpdateApplication(dto, recruiter, "recruiter"), ApplicationUpdateError);
}
