#pragma once
/* Effects as older versions of the Chrome app saved them, made into what they are today: the same sound with today's settings. */
#include "Project.h"

#include <string>
#include <vector>

namespace daw {

/* One saved effect as today's. An EQ with more bands of one kind than fit becomes two. */
std::vector<Json> upgraded (const Json& effect);
/* What a setting of an effect is called today, for its automation. */
std::string renamed (const Json& effect, const std::string& setting);

} // namespace daw
