#pragma once

#include <Epub/Page.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "activities/Activity.h"

class Epub;

// Shows a footnote's text in a box over the reader page, sized to the note up
// to a share of the screen; longer notes page inside the box. Back closes it,
// Confirm returns a FootnoteResult so the reader jumps to the note.
class EpubReaderFootnotePreviewActivity final : public Activity {
 public:
  struct Target {
    std::string itemHref;  // the spine file holding the note
    std::string anchor;    // the note's id, URI-decoded
    std::string label;     // the reference's text, e.g. "12"
    std::string jumpHref;  // the link as written, for the jump
  };

  // Reads and lays out the note; returns nullptr when the target is not a note
  // it can show (a chapter, a heading, a missing anchor, low memory), so the
  // caller jumps instead. Runs on the loop task: the EPUB parser is too deep
  // for the render task's stack. Takes the render lock while it works.
  static std::unique_ptr<EpubReaderFootnotePreviewActivity> tryCreate(GfxRenderer& renderer,
                                                                      MappedInputManager& mappedInput, const Epub& epub,
                                                                      Target target, std::unique_ptr<Page> page,
                                                                      int marginLeft, int marginTop,
                                                                      std::function<void()> drawStatusBar);

  // Use tryCreate(): this leaves the note unread and the box unmeasured.
  EpubReaderFootnotePreviewActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, Target target,
                                    std::unique_ptr<Page> page, int marginLeft, int marginTop,
                                    std::function<void()> drawStatusBar)
      : Activity("EpubReaderFootnotePreview", renderer, mappedInput),
        target(std::move(target)),
        page(std::move(page)),
        marginLeft(marginLeft),
        marginTop(marginTop),
        drawStatusBar(std::move(drawStatusBar)) {}

 private:
  struct Box {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
    int bodyX = 0;
    int bodyY = 0;
    int bodyWidth = 0;
    int bodyHeight = 0;
  };

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;

  bool layout(const std::string& html);
  Box measureBox(int bodyHeight) const;
  int contentHeight(const Page& notePage) const;
  void drawContents() const;
  void close();

  Target target;
  std::unique_ptr<Page> page;
  const int marginLeft;
  const int marginTop;
  // Draws the reader's status bar and clock over the page; may be empty.
  std::function<void()> drawStatusBar;

  std::vector<std::unique_ptr<Page>> notePages;
  int notePage = 0;
  Box box;
};
