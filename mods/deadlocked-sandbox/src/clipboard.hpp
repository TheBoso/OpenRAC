// The text on the system's clipboard, "" for none. The SDK puts text there (clipboard_set) but has no
// call that takes it.
#pragma once

#include <string>

namespace sandbox {

std::string clipboard_text();

}  // namespace sandbox
