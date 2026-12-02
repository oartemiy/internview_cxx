#include "handler_application_update.hpp"

#include "dto/application_dto.hpp"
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

    return ValueBuilder(application_service_.UpdateApplication(dto, auth.user_id, auth.role))
        .ExtractValue();
}

}  // namespace internview::handlers
