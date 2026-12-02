#include "handler_application_update.hpp"

#include "dto/application_dto.hpp"
#include "models/application_update_error.hpp"
#include "utils/common_handler.hpp"

namespace internview::handlers {

HandlerApplicationUpdate::HandlerApplicationUpdate(const ComponentConfig& config,
                                                   const ComponentContext& component_context)
    : HttpHandlerJsonBase(config, component_context),
      application_service_(config, component_context) {}

Value HandlerApplicationUpdate::HandleRequestJsonThrow(
    const HttpRequest& request, const Value& request_json,
    RequestContext& context) const {
    const auto auth = context.GetUserData<AuthResult>();
    const auto id = ParseUuidPathArg(request, "id");
    auto dto = ParseJsonBody<dto::application::UpdateDTO>(request_json);
    dto.id = id;

    try {
        return ValueBuilder(application_service_.UpdateApplication(dto, auth.user_id, auth.role))
            .ExtractValue();
    } catch (const models::ApplicationUpdateError& error) {
        using Kind = models::ApplicationUpdateError::Kind;
        const auto body = MakeObject("message", error.what());
        switch (error.GetKind()) {
            case Kind::kNotFound:
                throw ResourceNotFound(body);
            case Kind::kForbidden:
                throw Forbidden(body);
            case Kind::kInvalidEdit:
                throw ClientError(body);
        }
        throw;
    }
}

}  // namespace internview::handlers
