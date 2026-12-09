#include "ShelfFlow.h"

#include <Arduino.h>
#include <GfxRenderer.h>
#include <I18n.h>

#include <memory>

#include "MappedInputManager.h"
#include "activities/Activity.h"
#include "activities/RenderLock.h"
#include "activities/home/BookActions.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "activities/util/OptionSelectionActivity.h"
#include "util/ShelfFile.h"

namespace shelf_flow {
namespace {

// The result handler runs on the activity-manager task while the render task may be drawing the screen below:
// drawing the toast and flushing the display without the render lock raced with it (frozen screen).
void toast(Activity& host, GfxRenderer& r, const char* msg) {
  {
    RenderLock lock(host);
    BookActions::drawToast(r, msg);
  }
  delay(900);
  host.requestUpdate(true);
}

void storeAndToast(Activity& host, GfxRenderer& r, shelves::ShelfStore& store, const size_t index, const std::string& path) {
  if (store.contains(index, path)) {
    toast(host, r, tr(STR_SHELF_ALREADY));
  } else if (store.addBook(index, path) && ShelfFile::save(store)) {
    toast(host, r, tr(STR_SHELF_ADDED));
  } else {
    toast(host, r, tr(STR_SHELF_FULL));
  }
}

}  // namespace

void addBook(Activity& host, GfxRenderer& renderer, MappedInputManager& mappedInput, const std::string& bookPath) {
  auto store = std::make_shared<shelves::ShelfStore>();
  ShelfFile::load(*store);
  std::vector<std::string> options;
  for (const auto& s : store->shelves()) options.push_back(s.name);
  options.push_back(tr(STR_NEW_SHELF));
  host.startActivityForResult(
      std::make_unique<OptionSelectionActivity>(renderer, mappedInput, "ShelfPick",
                                                StrId::STR_ADD_TO_SHELF, options, 0, false, false),
      [&host, &renderer, &mappedInput, store, bookPath](const ActivityResult& result) {
        if (result.isCancelled) return;
        const size_t index = std::get<OptionSelectionResult>(result.data).index;
        if (index < store->shelves().size()) {
          storeAndToast(host, renderer, *store, index, bookPath);
          return;
        }
        host.startActivityForResult(
            std::make_unique<KeyboardEntryActivity>(renderer, mappedInput, tr(STR_SHELF_NAME), "",
                                                    shelves::ShelfStore::kMaxNameBytes),
            [&host, &renderer, &mappedInput, store, bookPath](const ActivityResult& kb) {
              if (kb.isCancelled) return;
              const int created = store->create(std::get<KeyboardResult>(kb.data).text);
              if (created < 0) {
                toast(host, renderer, tr(STR_SHELF_BAD_NAME));
                return;
              }
              storeAndToast(host, renderer, *store, static_cast<size_t>(created), bookPath);
            });
      });
}

}  // namespace shelf_flow
