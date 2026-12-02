#pragma once

#include <stdexcept>
#include <string>

namespace internview::models {

enum class ErrorKind {
    kNotFound,
    kInvalidInput,
    kAccessDenied,
    kConflict,
    kInvalidCredentials,
    kInvalidAccessToken,
    kInvalidRefreshToken,
    kIncorrectPassword,
    kInvalidFileExtension,
    kInconsistentData,
};

class OperationError final : public std::runtime_error {
public:
    OperationError(ErrorKind kind, const std::string& message)
        : std::runtime_error(message), kind_(kind) {}

    ErrorKind GetKind() const noexcept { return kind_; }

private:
    ErrorKind kind_;
};

}  // namespace internview::models
