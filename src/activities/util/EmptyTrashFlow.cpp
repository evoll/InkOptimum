#include "EmptyTrashFlow.h"

#include <Arduino.h>
#include <GfxRenderer.h>
#include <I18n.h>

#include <memory>

#include "MappedInputManager.h"
#include "activities/Activity.h"
#include "activities/RenderLock.h"
#include "activities/home/BookActions.h"
#include "activities/util/ConfirmationActivity.h"
#include "components/UITheme.h"
#include "util/RecycleBin.h"

namespace trash_flow {
namespace {
// Drawn under the render lock: the render task may be painting the screen below (see ShelfFlow).
void message(Activity& host, GfxRenderer& r, const char* text) {
  RenderLock lock(host);
  BookActions::drawToast(r, text);
}
}  // namespace

void emptyWithConfirmation(Activity& host, GfxRenderer& renderer, MappedInputManager& mappedInput,
                           std::function<void()> done) {
  if (RecycleBin::isEmpty()) {
    message(host, renderer, tr(STR_TRASH_IS_EMPTY));
    delay(900);
    host.requestUpdate(true);
    return;
  }
  host.startActivityForResult(
      std::make_unique<ConfirmationActivity>(renderer, mappedInput, std::string(tr(STR_EMPTY_TRASH)) + "?",
                                             tr(STR_EMPTY_TRASH_WARNING)),
      [&host, &renderer, done](const ActivityResult& result) {
        if (result.isCancelled) return;
        message(host, renderer, tr(STR_LOADING_POPUP));
        if (!RecycleBin::empty()) {
          message(host, renderer, tr(STR_UNKNOWN_ERROR));
          delay(1500);
        }
        if (done) done();
        host.requestUpdate(true);
      });
}

}  // namespace trash_flow
