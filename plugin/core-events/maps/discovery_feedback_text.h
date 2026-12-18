#pragma once

#include <string>
#include <string_view>

namespace discovery_feedback {

inline std::string message(std::string_view discoveredLabel, std::string_view localizedName) {
    // S14 pd2data.mpq, data/local/LNG/ENG/patchstring.tbl row 3227.
    constexpr std::string_view englishPrefix="New item discovered: ";
    std::string result;
    if(discoveredLabel.empty() || discoveredLabel=="Discovered") {
        result=englishPrefix;
    } else {
        result=discoveredLabel;
        // French places a space before the colon.
        result+=discoveredLabel=="Découvert"?" : ":": ";
    }
    result+=localizedName;
    return result;
}

}  // namespace discovery_feedback
