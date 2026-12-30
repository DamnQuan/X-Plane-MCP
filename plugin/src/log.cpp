#include "log.h"

#include <cstdarg>
#include <cstdio>
#include <cstring>

#include "XPLMUtilities.h"

namespace xpmcp {

void logf(const char* fmt, ...) {
    char buf[1024];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    char line[1100];
    std::snprintf(line, sizeof(line), "[X-Plane-MCP] %s\n", buf);
    XPLMDebugString(line);
}

} // namespace xpmcp
