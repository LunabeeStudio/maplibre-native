#import <Foundation/Foundation.h>

#include <mln/i18n/number_format.hpp>

#include "utf8.hpp"

namespace mln {
namespace platform {

std::string formatNumber(double number, const std::string& localeId, const std::string& currency,
                         std::optional<uint8_t> minFractionDigits,
                         std::optional<uint8_t> maxFractionDigits) {
  // Create a new formatter each time to avoid state pollution between calls
  NSNumberFormatter* numberFormatter = [[NSNumberFormatter alloc] init];

  numberFormatter.locale =
      !localeId.empty() ? [NSLocale localeWithLocaleIdentifier:detail::stringFromUTF8(localeId)]
                        : nil;
  numberFormatter.currencyCode = !currency.empty() ? detail::stringFromUTF8(currency) : nil;

  if (currency.empty()) {
    numberFormatter.numberStyle = NSNumberFormatterDecimalStyle;
  } else {
    numberFormatter.numberStyle = NSNumberFormatterCurrencyStyle;
    if (minFractionDigits) {
      numberFormatter.minimumFractionDigits = *minFractionDigits;
    }
    if (maxFractionDigits) {
      numberFormatter.maximumFractionDigits = *maxFractionDigits;
    }
  }
  if (minFractionDigits) {
    numberFormatter.minimumFractionDigits = *minFractionDigits;
    if (!maxFractionDigits && numberFormatter.maximumFractionDigits < *minFractionDigits) {
      numberFormatter.maximumFractionDigits = *minFractionDigits;
    }
  }
  if (maxFractionDigits) {
    numberFormatter.maximumFractionDigits = *maxFractionDigits;
    if (!minFractionDigits && numberFormatter.minimumFractionDigits > *maxFractionDigits) {
      numberFormatter.minimumFractionDigits = *maxFractionDigits;
    }
  }
  NSString* formatted = [numberFormatter stringFromNumber:@(number)];
  const char* utf8 = formatted.UTF8String;
  if (!utf8) {
    throw util::LocaleException("Platform number formatting failed");
  }
  return std::string(utf8, [formatted lengthOfBytesUsingEncoding:NSUTF8StringEncoding]);
}

}  // namespace platform
}  // namespace mln
