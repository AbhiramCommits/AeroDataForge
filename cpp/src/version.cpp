#include "aerodata/version.hpp"

namespace aerodata {

const std::string& version() {
    static const std::string value{kVersion};
    return value;
}

}  // namespace aerodata
