#pragma once

#include "BvhTypes.hpp"
#include "MotionIOTypes.hpp"

#include <string>

namespace KomaEngine::MotionIO
{
    MotionIOResult<BvhClip> ParseBvhFromString(const std::string& text, const std::string& sourceName = "<string>");
    MotionIOResult<BvhClip> ParseBvhFile(const std::string& path);
}
