#pragma once

#include <stdexcept>

namespace internview::models {

class ApplicationUpdateError final : public std::runtime_error {
public:
    enum class Kind { kNotFound, kForbidden, kInvalidEdit };

    ApplicationUpdateError(Kind kind, const std::string& message)
        : std::runtime_error(message), kind_(kind) {}

    Kind GetKind() const noexcept { return kind_; }

private:
    Kind kind_;
};

}  // namespace internview::models
