#pragma once

#include "models/operation_error.hpp"
#include "userver/formats/json/inline.hpp"
#include "userver/server/handlers/exceptions.hpp"

namespace internview::handlers {

using Forbidden = userver::server::handlers::ExceptionWithCode<
    userver::server::handlers::HandlerErrorCode::kForbidden>;

[[noreturn]] inline void ThrowHttpError(const models::OperationError& error) {
    namespace http = userver::server::handlers;
    using models::ErrorKind;

    const auto body = userver::formats::json::MakeObject("message", error.what());
    switch (error.GetKind()) {
        case ErrorKind::kNotFound:
            throw http::ResourceNotFound(body);
        case ErrorKind::kInvalidInput:
        case ErrorKind::kInvalidFileExtension:
            throw http::ClientError(body);
        case ErrorKind::kAccessDenied:
        case ErrorKind::kIncorrectPassword:
            throw Forbidden(body);
        case ErrorKind::kConflict:
            throw http::ConflictError(body);
        case ErrorKind::kInvalidCredentials:
        case ErrorKind::kInvalidAccessToken:
        case ErrorKind::kInvalidRefreshToken:
            throw http::Unauthorized(body);
        case ErrorKind::kInconsistentData:
            throw http::InternalServerError(body);
    }
    throw http::InternalServerError(body);
}

}  // namespace internview::handlers
