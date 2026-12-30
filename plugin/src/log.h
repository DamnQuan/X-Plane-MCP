#pragma once

namespace xpmcp {

// Writes one line to X-Plane's debug output (Log.txt via XPLMDebugString).
// Thread-safe: XPLMDebugString is callable from any thread.
void logf(const char* fmt, ...);

} // namespace xpmcp
