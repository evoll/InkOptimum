#pragma once

#include <functional>

class Activity;
class GfxRenderer;
class MappedInputManager;

namespace trash_flow {
// "Empty recycle bin": ask, delete, show a message. `done` runs on `host` after anything was (or could not be)
// deleted, not after a cancel.
void emptyWithConfirmation(Activity& host, GfxRenderer& renderer, MappedInputManager& mappedInput,
                           std::function<void()> done = {});
}  // namespace trash_flow
