#include "core/Version.h"
#include "core/VersionConfig.h"

namespace morphogen {

std::string_view version()
{
    return config::kVersion;
}

}
