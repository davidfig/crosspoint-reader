#include "EpubReaderFootnotePreviewActivity.h"

#include <Epub.h>
#include <Epub/blocks/ImageBlock.h>
#include <Epub/parsers/FootnoteNoteExtractor.h>
#include <FontCacheManager.h>
#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstdio>

#include "CrossPointSettings.h"
#include "HapticFeedback.h"
#include "MappedInputManager.h"
#include "components/UITheme.h"
#include "components/themes/BaseTheme.h"
#include "fontIds.h"
#include "util/DictHtmlPages.h"

namespace {
constexpr int BOX_GAP = 6;       // between the box and the screen edges or hints
constexpr int BOX_PADDING = 10;  // inside the frame
constexpr int MAX_BOX_PERCENT = 60;
// Slice size handed to the extractor; 4 KB keeps SD reads few on large files
// for a short-lived buffer freed before layout.
constexpr size_t STREAM_CHUNK = 4096;
// Above this, finding the note can take long enough to need feedback.
constexpr size_t LOADING_POPUP_BYTES = 128 * 1024;

class ExtractorSink final : public Print {
 public:
  explicit ExtractorSink(FootnoteNoteExtractor& extractor) : extractor(extractor) {}
  size_t write(uint8_t c) override { return write(&c, 1); }
  // A short write tells the ZIP reader to stop once the note is decided.
  size_t write(const uint8_t* data, size_t size) override {
    return extractor.feed(reinterpret_cast<const char*>(data), size) ? size : 0;
  }

 private:
  FootnoteNoteExtractor& extractor;
};

bool extractNote(const Epub& epub, const std::string& itemHref, const std::string& anchor, std::string& html) {
  if (itemHref.empty() || anchor.empty()) return false;
  // Heap-held to keep its depth stacks (about 0.6 KB) off the loop task's stack; freed on return.
  auto extractor = makeUniqueNoThrow<FootnoteNoteExtractor>(anchor.c_str());
  if (!extractor) {
    LOG_ERR("FNP", "OOM: note extractor");
    return false;
  }
  ExtractorSink sink(*extractor);
  epub.readItemContentsToStream(itemHref, sink, STREAM_CHUNK, /*allowEarlyStop=*/true);
  const auto status = extractor->finish();
  if (status != FootnoteNoteExtractor::Status::Found) {
    LOG_DBG("FNP", "No previewable note for #%s (status %u)", anchor.c_str(), static_cast<unsigned>(status));
    return false;
  }
  html.swap(extractor->html());
  return true;
}
}  // namespace

std::unique_ptr<EpubReaderFootnotePreviewActivity> EpubReaderFootnotePreviewActivity::tryCreate(
    GfxRenderer& renderer, MappedInputManager& mappedInput, const Epub& epub, Target target, std::unique_ptr<Page> page,
    const int marginLeft, const int marginTop, std::function<void()> drawStatusBar) {
  RenderLock lock;
  size_t itemSize = 0;
  if (renderer.hasFrameBuffer() && epub.getItemSize(target.itemHref, &itemSize) && itemSize >= LOADING_POPUP_BYTES) {
    GUI.drawPopup(renderer, tr(STR_LOADING));
  }
  std::string html;
  if (!extractNote(epub, target.itemHref, target.anchor, html)) return nullptr;

  auto preview = makeUniqueNoThrow<EpubReaderFootnotePreviewActivity>(
      renderer, mappedInput, std::move(target), std::move(page), marginLeft, marginTop, std::move(drawStatusBar));
  if (!preview) {
    LOG_ERR("FNP", "OOM: EpubReaderFootnotePreviewActivity");
    return nullptr;
  }
  if (!preview->layout(html)) return nullptr;
  return preview;
}

EpubReaderFootnotePreviewActivity::Box EpubReaderFootnotePreviewActivity::measureBox(const int bodyHeight) const {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const auto orientation = renderer.getOrientation();
  const bool clockwise = orientation == GfxRenderer::Orientation::LandscapeClockwise;
  const bool counterClockwise = orientation == GfxRenderer::Orientation::LandscapeCounterClockwise;
  const bool inverted = orientation == GfxRenderer::Orientation::PortraitInverted;
  int top = 0;
  int right = 0;
  int bottom = 0;
  int left = 0;
  renderer.getOrientedViewableTRBL(&top, &right, &bottom, &left);
  // Button hints sit on the physical bottom edge: a side strip in landscape,
  // the top in inverted portrait. Touch boards draw no hints.
  const bool hints = !BaseTheme::buttonHintsHidden();
  const int sideHints = hints ? metrics.sideButtonHintsWidth : 0;
  const int edgeLeft = std::max(left, clockwise ? sideHints : 0);
  const int edgeRight = std::max(right, counterClockwise ? sideHints : 0);
  const int edgeTop = std::max(top, inverted ? metrics.buttonHintsHeight : 0);
  // The box stays above the reader's status bar, and above bottom hints.
  const bool bottomHints = !(clockwise || counterClockwise || inverted) && metrics.buttonHintsHeight > 0;
  const int edgeBottom = bottomHints ? std::max(bottom, metrics.buttonHintsHeight)
                                     : bottom + (drawStatusBar ? UITheme::getReaderStatusBarHeight() : 0);
  const int screenWidth = renderer.getScreenWidth();
  const int screenHeight = renderer.getScreenHeight();
  const int inset = metrics.popupFrameThickness + BOX_PADDING;
  // The header is always reserved so both layout passes see the same body height.
  const int headerHeight = renderer.getLineHeight(UI_10_FONT_ID) + BOX_PADDING / 2;

  Box b;
  b.x = edgeLeft + BOX_GAP;
  b.width = screenWidth - edgeLeft - edgeRight - BOX_GAP * 2;
  b.bodyWidth = b.width - inset * 2;
  const int chrome = inset * 2 + headerHeight;
  const int maxHeight = (screenHeight - edgeTop - edgeBottom) * MAX_BOX_PERCENT / 100;
  b.bodyHeight = bodyHeight > 0 ? std::min(bodyHeight, maxHeight - chrome) : maxHeight - chrome;
  b.height = chrome + b.bodyHeight;
  b.y = screenHeight - edgeBottom - BOX_GAP - b.height;
  b.bodyX = b.x + inset;
  b.bodyY = b.y + inset + headerHeight;
  return b;
}

int EpubReaderFootnotePreviewActivity::contentHeight(const Page& notePage) const {
  const int fontId = SETTINGS.getReaderFontId();
  int height = 0;
  for (const auto& element : notePage.elements) {
    int elementFont = fontId;
    if (element->getTag() == TAG_PageLine) {
      elementFont = static_cast<const PageLine&>(*element).getBlock()->blockFontId(fontId);
    }
    height = std::max(height, element->yPos + renderer.getLineHeight(elementFont));
  }
  return height;
}

bool EpubReaderFootnotePreviewActivity::layout(const std::string& html) {
  // Lay out at the largest box first; a note that fits one page then shrinks the box to its text.
  box = measureBox(0);
  if (box.bodyWidth <= 0 || box.bodyHeight <= 0) return false;
  if (!buildDictionaryHtmlPages(renderer, html, static_cast<uint16_t>(box.bodyWidth),
                                static_cast<uint16_t>(box.bodyHeight), notePages) ||
      notePages.empty()) {
    LOG_ERR("FNP", "Note layout failed for #%s", target.anchor.c_str());
    notePages.clear();
    return false;
  }
  box = measureBox(notePages.size() == 1 ? contentHeight(*notePages[0]) : 0);
  return true;
}

void EpubReaderFootnotePreviewActivity::onEnter() {
  Activity::onEnter();
  requestUpdate();
}

void EpubReaderFootnotePreviewActivity::onExit() {
  Activity::onExit();
  // An image on the page underneath may have filled the shared image cache.
  ImageBlock::releaseRenderCache();
}

void EpubReaderFootnotePreviewActivity::close() {
  ActivityResult result;
  result.isCancelled = true;
  setResult(std::move(result));
  finish();
}

void EpubReaderFootnotePreviewActivity::loop() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    close();
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm) || mappedInput.wasPowerSingleClick()) {
    ActivityResult result;
    result.data = FootnoteResult{target.jumpHref};
    setResult(std::move(result));
    finish();
    return;
  }

  const int pageCount = static_cast<int>(notePages.size());
  bool next = mappedInput.wasReleased(MappedInputManager::Button::PageForward) ||
              mappedInput.wasReleased(MappedInputManager::Button::NavNext);
  const bool previous = mappedInput.wasReleased(MappedInputManager::Button::PageBack) ||
                        mappedInput.wasReleased(MappedInputManager::Button::NavPrevious);

  int touchX = 0;
  int touchY = 0;
  if (mappedInput.hasTouch() && mappedInput.wasScreenTapped(touchX, touchY)) {
    const bool inside = touchX >= box.x && touchX < box.x + box.width && touchY >= box.y && touchY < box.y + box.height;
    if (!inside) {
      haptic_feedback::touchAction();
      close();
      return;
    }
    next = true;
  }

  int wanted = notePage;
  if (next && notePage + 1 < pageCount) wanted = notePage + 1;
  if (previous && notePage > 0) wanted = notePage - 1;
  if (wanted != notePage) {
    {
      RenderLock lock;
      notePage = wanted;
    }
    requestUpdate();
  }
}

void EpubReaderFootnotePreviewActivity::drawContents() const {
  const int fontId = SETTINGS.getReaderFontId();
  if (page) page->render(renderer, fontId, marginLeft, marginTop);
  if (drawStatusBar) {
    drawStatusBar();
    // Bottom button hints cover the status bar; clear it so it does not show
    // between the buttons.
    const int hintsHeight = UITheme::getInstance().getMetrics().buttonHintsHeight;
    if (renderer.getOrientation() == GfxRenderer::Orientation::Portrait && hintsHeight > 0) {
      renderer.fillRect(0, renderer.getScreenHeight() - hintsHeight, renderer.getScreenWidth(), hintsHeight, false);
    }
  }

  const int frame = UITheme::getInstance().getMetrics().popupFrameThickness;
  renderer.fillRect(box.x, box.y, box.width, box.height, true);
  renderer.fillRect(box.x + frame, box.y + frame, box.width - frame * 2, box.height - frame * 2, false);

  const int headerY = box.y + frame + BOX_PADDING;
  if (!target.label.empty()) {
    const std::string label =
        renderer.truncatedText(UI_10_FONT_ID, target.label.c_str(), box.bodyWidth / 2, EpdFontFamily::BOLD);
    renderer.drawText(UI_10_FONT_ID, box.bodyX, headerY, label.c_str(), true, EpdFontFamily::BOLD);
  }
  if (notePages.size() > 1) {
    char counter[16];
    snprintf(counter, sizeof(counter), "%d/%d", notePage + 1, static_cast<int>(notePages.size()));
    const int counterX = box.bodyX + box.bodyWidth - renderer.getTextWidth(UI_10_FONT_ID, counter);
    renderer.drawText(UI_10_FONT_ID, counterX, headerY, counter);
  }

  if (notePage < static_cast<int>(notePages.size())) {
    notePages[notePage]->render(renderer, fontId, box.bodyX, box.bodyY);
  }
}

void EpubReaderFootnotePreviewActivity::render(RenderLock&&) {
  // Scan pass records the glyphs both pages need, so SD fonts load in one batch.
  if (auto* fcm = renderer.getFontCacheManager()) {
    auto scope = fcm->createPrewarmScope();
    drawContents();
    scope.endScanAndPrewarm();
  }
  renderer.clearScreen();
  drawContents();

  const int pageCount = static_cast<int>(notePages.size());
  const auto labels =
      mappedInput.mapLabels(tr(STR_BACK), tr(STR_OPEN), notePage > 0 ? "<" : "", notePage + 1 < pageCount ? ">" : "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}
