#pragma once

#include <mln/storage/resource.hpp>
#include <mln/storage/response.hpp>
#include <mln/util/expected.hpp>

#include <functional>
#include <string>

namespace mln {

class ResourceTransform {
public:
    // The URL to load instead, or the error to fail the request with. A failed
    // request is never sent. When the error's reason allows a retry, the retry
    // calls the transform again.
    using Result = expected<std::string, Response::Error>;
    using FinishedCallback = std::function<void(Result)>;
    using TransformCallback = std::function<void(Resource::Kind kind, const std::string& url, FinishedCallback)>;

    ResourceTransform(TransformCallback = {});
    void transform(Resource::Kind, const std::string& url, FinishedCallback);
    explicit operator bool() const { return bool(transformCallback); }

private:
    TransformCallback transformCallback;
};

} // namespace mln
