#pragma once

#include <string>
#include <string_view>

namespace discovery_feedback {

inline std::string message(std::string_view discoveredLabel, std::string_view localizedName) {
    // Vincent's wording. PD2 S14 says "New item discovered: " (patchstring.tbl row 3227).
    constexpr std::string_view englishPrefix="Holy Grail New Item Discovered: ";
    // Yellow: blue lines in chat are item drops. Chat prints the string files' ÿc9 as text; U+E07E is what the game
    // turns that lead into.
    std::string result="\xEE\x81\xBE" "9";
    if(discoveredLabel.empty() || discoveredLabel=="Discovered") {
        result+=englishPrefix;
    } else {
        result+=discoveredLabel;
        // French places a space before the colon.
        result+=discoveredLabel=="Découvert"?" : ":": ";
    }
    result+=localizedName;
    return result;
}

}  // namespace discovery_feedback
