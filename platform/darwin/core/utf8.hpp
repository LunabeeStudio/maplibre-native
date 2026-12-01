#pragma once

#import <Foundation/Foundation.h>

#include <mln/util/exception.hpp>
#include <string>

namespace mln::platform::detail {

inline NSString* stringFromUTF8(const std::string& value) {
    NSString* result = [[NSString alloc] initWithBytes:value.data() length:value.size() encoding:NSUTF8StringEncoding];
    if (!result) {
        throw util::LocaleException("Invalid UTF-8 in locale expression");
    }
    return result;
}

} // namespace mln::platform::detail
