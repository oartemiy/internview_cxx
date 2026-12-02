#pragma once

#include <utility>

#include "handlers/http_error.hpp"
#include "userver/components/component_context.hpp"
#include "userver/server/middlewares/configuration.hpp"
#include "userver/server/middlewares/http_middleware_base.hpp"

namespace internview::handlers {

class OperationErrorMiddleware final : public userver::server::middlewares::HttpMiddlewareBase {
public:
    static constexpr std::string_view kName = "operation-error-middleware";

    explicit OperationErrorMiddleware(const userver::server::handlers::HttpHandlerBase&) {}

private:
    void HandleRequest(userver::server::http::HttpRequest& request,
                       userver::server::request::RequestContext& context) const override {
        try {
            Next(request, context);
        } catch (const models::OperationError& error) {
            ThrowHttpError(error);
        }
    }
};

using OperationErrorMiddlewareFactory =
    userver::server::middlewares::SimpleHttpMiddlewareFactory<OperationErrorMiddleware>;

class OperationErrorPipelineBuilder final : public userver::server::middlewares::PipelineBuilder {
public:
    static constexpr std::string_view kName = "operation-error-pipeline-builder";

    OperationErrorPipelineBuilder(const userver::components::ComponentConfig& config,
                                  const userver::components::ComponentContext& context)
        : PipelineBuilder(config, context),
          default_builder_(context.FindComponent<PipelineBuilder>()) {}

    userver::server::middlewares::MiddlewaresList BuildPipeline(
        userver::server::middlewares::MiddlewaresList pipeline) const override {
        auto middlewares = default_builder_.BuildPipeline(std::move(pipeline));
        // Translate operation errors before outer middleware catches std::exception.
        middlewares.emplace_back(OperationErrorMiddleware::kName);
        return middlewares;
    }

private:
    const PipelineBuilder& default_builder_;
};

}  // namespace internview::handlers
