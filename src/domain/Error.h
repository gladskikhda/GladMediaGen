#pragma once

#include <QString>
#include <optional>
#include <utility>
#include <variant>

namespace gladmediagen::domain {

enum class RetryKind {
    Never,
    ReadOnly,
    UserDecision,
};

enum class ErrorCode {
    DiskFull,
    MissingAsset,
    Conflict,
    InvalidProfile,
    Credentials,
    RateLimit,
    TransportUnknown,
    Expired,
    InvalidMedia,
    PermissionDenied,
    ValidationFailed,
    Internal,
};

struct Error {
    ErrorCode code = ErrorCode::Internal;
    std::optional<QString> field;
    QString safeMessage;
    RetryKind retryKind = RetryKind::Never;
};

template <typename T>
class Result {
public:
    static Result success(T value) { return Result(std::move(value)); }
    static Result failure(Error error) { return Result(std::move(error)); }

    bool ok() const { return std::holds_alternative<T>(data_); }
    explicit operator bool() const { return ok(); }

    const T &value() const & { return std::get<T>(data_); }
    T &value() & { return std::get<T>(data_); }
    T &&value() && { return std::get<T>(std::move(data_)); }

    const Error &error() const & { return std::get<Error>(data_); }
    Error &error() & { return std::get<Error>(data_); }

private:
    explicit Result(T value) : data_(std::move(value)) {}
    explicit Result(Error error) : data_(std::move(error)) {}

    std::variant<T, Error> data_;
};

class Status {
public:
    static Status success() { return Status(); }
    static Status failure(Error error) { return Status(std::move(error)); }

    bool ok() const { return !error_.has_value(); }
    explicit operator bool() const { return ok(); }

    const Error &error() const & { return *error_; }
    Error &error() & { return *error_; }

private:
    Status() = default;
    explicit Status(Error error) : error_(std::move(error)) {}

    std::optional<Error> error_;
};

}  // namespace gladmediagen::domain
