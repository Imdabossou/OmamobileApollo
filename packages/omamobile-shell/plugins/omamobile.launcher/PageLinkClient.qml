// SPDX-License-Identifier: MIT
import QtQuick
import "PageLink.js" as PageLink

// A full-screen page's side of PageLink.js: the page (its `opened`, and
// `reveal` while it slides) loads this file from here, so every plugin
// shares the one script, and sets itself as `page`.
Item {
  id: client
  property var page: null
  // Until it has slid away, so it doesn't change size on its way out.
  readonly property bool shown: !!page && (page.opened === true || page.reveal > 0)
  onShownChanged: shown ? PageLink.show(page) : PageLink.hide(page)
  Component.onDestruction: PageLink.hide(page)
}
