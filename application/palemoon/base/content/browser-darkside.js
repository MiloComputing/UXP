# -*- indent-tabs-mode: nil; js-indent-level: 2 -*-
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.

// Darkside: the Netscape 7 / Mozilla Suite parts of the browser window.

/**
 * Toolbar grippies. Each toolbar in the navigator toolbox (grippy.xml) has a
 * grippy at its start; clicking it collapses the toolbar into a tab in the
 * tray under the toolbox. "moz-collapsed" is kept apart from "collapsed",
 * which View > Show/Hide uses, as in the Mozilla Suite.
 */
var DarksideGrippy = {
  get tray() {
    return document.getElementById("collapsed-tray");
  },

  init: function() {
    // Only the Modern and Classic themes style grippies; any other theme
    // gets the fallback in browser.css, or the grippies have no size.
    let skin = "";
    try {
      skin = Services.prefs.getCharPref("general.skins.selectedSkin");
    } catch (e) {}
    if (skin != "darkside-modern" && skin != "darkside-classic") {
      document.documentElement.setAttribute("darksidegrippy", "fallback");
    }
    for (let toolbar of this._toolbars()) {
      if (toolbar.getAttribute("moz-collapsed") == "true") {
        this._addTab(toolbar);
      }
    }
  },

  _toolbars: function() {
    let toolbox = document.getElementById("navigator-toolbox");
    let list = Array.filter(toolbox.childNodes, n => n.localName == "toolbar");
    return list.concat(toolbox.externalToolbars || []);
  },

  collapse: function(aToolbar) {
    if (!aToolbar || !aToolbar.id || aToolbar.getAttribute("customizing") == "true") {
      return;
    }
    aToolbar.setAttribute("moz-collapsed", "true");
    document.persist(aToolbar.id, "moz-collapsed");
    this._addTab(aToolbar);
  },

  expand: function(aToolbarId) {
    let toolbar = document.getElementById(aToolbarId);
    let tab = document.getElementById("moz_tb_collapsed_" + aToolbarId);
    if (tab) {
      tab.parentNode.removeChild(tab);
    }
    if (toolbar) {
      toolbar.setAttribute("moz-collapsed", "false");
      document.persist(toolbar.id, "moz-collapsed");
    }
    this._updateTray();
  },

  _addTab: function(aToolbar) {
    if (document.getElementById("moz_tb_collapsed_" + aToolbar.id)) {
      return;
    }
    let tab = document.createElement("toolbargrippy");
    tab.id = "moz_tb_collapsed_" + aToolbar.id;
    tab.className = "toolbar-grippy";
    tab.setAttribute("tbgrippy-collapsed", "true");
    let name = aToolbar.getAttribute("toolbarname");
    if (name) {
      tab.setAttribute("tooltiptext", name);
    }
    let arrow = document.createElement("image");
    arrow.className = "toolbargrippy-arrow";
    tab.appendChild(arrow);
    let texture = document.createElement("spacer");
    texture.className = "toolbargrippy-texture";
    texture.setAttribute("flex", "1");
    tab.appendChild(texture);
    let toolbarId = aToolbar.id;
    tab.addEventListener("click", function(aEvent) {
      if (aEvent.button == 0) {
        DarksideGrippy.expand(toolbarId);
      }
    }, false);
    this.tray.appendChild(tab);
    this._updateTray();
  },

  _updateTray: function() {
    let holder = document.getElementById("collapsed-tray-holder");
    holder.hidden = !this.tray.hasChildNodes();
  }
};

/**
 * Back and Forward dropmarkers: each lists the pages behind or ahead of the
 * current one in this tab, nearest first, like Netscape 7.
 */
function DarksideFillHistoryPopup(aPopup, aForward) {
  while (aPopup.hasChildNodes()) {
    aPopup.removeChild(aPopup.lastChild);
  }
  let sessionHistory = gBrowser.webNavigation.sessionHistory;
  let index = sessionHistory.index;
  let count = sessionHistory.count;
  const MAX_ITEMS = 15;
  let items = 0;
  for (let j = aForward ? index + 1 : index - 1;
       j >= 0 && j < count && items < MAX_ITEMS;
       j += aForward ? 1 : -1, items++) {
    let entry = sessionHistory.getEntryAtIndex(j, false);
    let item = document.createElement("menuitem");
    let uri = entry.URI.spec;
    item.setAttribute("label", entry.title || uri);
    item.setAttribute("uri", uri);
    item.setAttribute("index", j);
    aPopup.appendChild(item);
  }
  return items > 0;
}

function DarksideBackForwardCommand(aEvent, aForward) {
  let button = aEvent.currentTarget;
  if (aEvent.target == button) {
    if (aForward) {
      BrowserForward(aEvent);
    } else {
      BrowserBack(aEvent);
    }
  } else {
    gotoHistoryIndex(aEvent);
  }
}

/**
 * The Search button next to the location bar searches for what is typed
 * there, with the engine picked from the round button on its left; with
 * nothing typed it opens that engine's home page.
 */
var DarksideSearch = {
  get engine() {
    return Services.search.currentEngine || Services.search.defaultEngine;
  },

  search: function(aEvent) {
    let text = gURLBar.value.trim();
    let typed = gBrowser.userTypedValue;
    let engine = this.engine;
    if (!engine) {
      return;
    }
    let where = whereToOpenLink(aEvent, false, true);
    if (!typed || !text) {
      let home = engine.searchForm;
      if (home) {
        openUILinkIn(home, where);
      }
      return;
    }
    let submission = engine.getSubmission(text, null, "searchbar");
    if (!submission) {
      return;
    }
    gURLBar.handleRevert();
    openUILinkIn(submission.uri.spec, where, { postData: submission.postData });
  },

  fillEngines: function(aPopup) {
    while (aPopup.hasChildNodes()) {
      aPopup.removeChild(aPopup.lastChild);
    }
    let current = this.engine;
    for (let engine of Services.search.getVisibleEngines()) {
      let item = document.createElement("menuitem");
      item.setAttribute("type", "radio");
      item.setAttribute("name", "darkside-search-engine");
      item.setAttribute("label", engine.name);
      if (engine.iconURI) {
        item.setAttribute("image", engine.iconURI.spec);
        item.className = "menuitem-iconic";
      }
      if (current && engine.name == current.name) {
        item.setAttribute("checked", "true");
      }
      item.engine = engine;
      aPopup.appendChild(item);
    }
  },

  selectEngine: function(aEvent) {
    if (aEvent.target.engine) {
      Services.search.currentEngine = aEvent.target.engine;
    }
  }
};

/**
 * My Sidebar: the selected panel fills the sidebar and the headers of the
 * other panels stack above and below it, as in Netscape 7. The panels are
 * the "sidebar" group broadcasters; Pale Moon's toggleSidebar loads them.
 */
var DarksideSidebar = {
  // Open My Sidebar on its Search panel and put the cursor in its box.
  openSearchPanel: function() {
    toggleSidebar("viewSearchSidebar", true);
    let focusBox = function() {
      let doc = document.getElementById("sidebar").contentDocument;
      let box = doc && doc.getElementById("search-text");
      if (box) {
        box.focus();
        box.select();
        return true;
      }
      return false;
    };
    if (!focusBox()) {
      let sidebar = document.getElementById("sidebar");
      sidebar.addEventListener("load", function onLoad() {
        sidebar.removeEventListener("load", onLoad, true);
        setTimeout(focusBox, 0);
      }, true);
    }
  },

  // Every tab My Sidebar can hold, in the order the Customize dialog lists
  // them. darkside.sidebar.panels is the tabs in My Sidebar, in order;
  // darkside.sidebar.hidden is those the Tabs menu has turned off.
  AVAILABLE: ["viewSearchSidebar", "viewBookmarksSidebar", "viewHistorySidebar",
              "viewNewsSidebar", "viewWeatherSidebar", "viewStocksSidebar",
              "viewAddressBookSidebar"],
  PANELS_PREF: "darkside.sidebar.panels",
  HIDDEN_PREF: "darkside.sidebar.hidden",

  _list: function(aPref) {
    let value = Services.prefs.getCharPref(aPref, "");
    return value.split(",").filter(id => this.AVAILABLE.indexOf(id) >= 0);
  },

  // the tabs in My Sidebar, turned off or not
  get panels() {
    return this._list(this.PANELS_PREF);
  },

  get hiddenPanels() {
    return this._list(this.HIDDEN_PREF);
  },

  // the tabs that show
  get PANELS() {
    let hidden = this.hiddenPanels;
    return this.panels.filter(id => hidden.indexOf(id) < 0);
  },

  setPanels: function(aPanels, aHidden) {
    Services.prefs.setCharPref(this.PANELS_PREF, aPanels.join(","));
    Services.prefs.setCharPref(this.HIDDEN_PREF,
                               aHidden.filter(id => aPanels.indexOf(id) >= 0).join(","));
  },

  title: function(aId) {
    let broadcaster = document.getElementById(aId);
    return broadcaster ? (broadcaster.getAttribute("sidebartitle") ||
                          broadcaster.getAttribute("label")) : aId;
  },

  // Tabs added in later versions, put into a My Sidebar the user already
  // customized (otherwise only new profiles would get them).
  NEW_PANELS: [[2, ["viewNewsSidebar", "viewWeatherSidebar", "viewStocksSidebar"]]],
  VERSION_PREF: "darkside.sidebar.version",

  _migrate: function() {
    let version = Services.prefs.getIntPref(this.VERSION_PREF, 1);
    let latest = this.NEW_PANELS[this.NEW_PANELS.length - 1][0];
    if (version >= latest) {
      return;
    }
    Services.prefs.setIntPref(this.VERSION_PREF, latest);
    if (!Services.prefs.prefHasUserValue(this.PANELS_PREF)) {
      return;
    }
    let panels = this.panels;
    for (let [v, ids] of this.NEW_PANELS) {
      if (v > version) {
        panels = panels.concat(ids.filter(id => panels.indexOf(id) < 0));
      }
    }
    Services.prefs.setCharPref(this.PANELS_PREF, panels.join(","));
  },

  init: function() {
    let box = document.getElementById("sidebar-box");
    this._migrate();
    this._buildHeaders();
    // a tab taken out of My Sidebar in another session doesn't come back
    let current = box.getAttribute("sidebarcommand");
    if (!box.hidden && current && this.PANELS.indexOf(current) < 0) {
      this._showOther();
    }
    let observer = new MutationObserver(() => this.update());
    observer.observe(box, { attributes: true, attributeFilter: ["sidebarcommand", "hidden"] });
    Services.prefs.addObserver(this.PANELS_PREF, this, false);
    Services.prefs.addObserver(this.HIDDEN_PREF, this, false);
    window.addEventListener("unload", () => {
      Services.prefs.removeObserver(this.PANELS_PREF, this);
      Services.prefs.removeObserver(this.HIDDEN_PREF, this);
    }, false);
    this.update();
  },

  observe: function(aSubject, aTopic, aData) {
    if (aTopic != "nsPref:changed") {
      return;
    }
    this._buildHeaders();
    let box = document.getElementById("sidebar-box");
    let current = box.getAttribute("sidebarcommand");
    if (!box.hidden && current && this.PANELS.indexOf(current) < 0) {
      this._showOther();
    }
    this.update();
  },

  // the selected tab was turned off or taken out: show the first one left,
  // or close My Sidebar if none is
  _showOther: function() {
    let panels = this.PANELS;
    if (panels.length) {
      toggleSidebar(panels[0], true);
    } else {
      toggleSidebar();
    }
  },

  _buildHeaders: function() {
    let top = document.getElementById("sidebar-panels-top");
    let bottom = document.getElementById("sidebar-panels-bottom");
    for (let parent of [top, bottom]) {
      while (parent.hasChildNodes()) {
        parent.removeChild(parent.lastChild);
      }
    }
    for (let id of this.PANELS) {
      if (!document.getElementById(id)) {
        continue;
      }
      // Laid out like the Mozilla Suite sidebar tab: left cap, text, and
      // the curved right end (top image over a stretchy bottom) for Modern;
      // twisty, text and grip texture for Classic. Each theme hides the
      // parts it doesn't use.
      let header = document.createElement("hbox");
      header.className = "sidebar-panel-header";
      header.setAttribute("panel", id);
      header.setAttribute("context", "sidebar-tab-context");
      let twisty = document.createElement("image");
      twisty.className = "sidebar-tab-twisty";
      header.appendChild(twisty);
      let leftBox = document.createElement("hbox");
      leftBox.className = "sidebar-tab-left-box";
      let left = document.createElement("box");
      left.className = "sidebar-tab-left";
      leftBox.appendChild(left);
      let label = document.createElement("label");
      label.className = "sidebar-tab-text";
      label.setAttribute("value", this.title(id));
      label.setAttribute("crop", "end");
      leftBox.appendChild(label);
      header.appendChild(leftBox);
      let rightBox = document.createElement("vbox");
      rightBox.className = "sidebar-tab-right-box";
      rightBox.setAttribute("flex", "1");
      let rightTop = document.createElement("hbox");
      rightTop.className = "sidebar-tab-right-top-box";
      let rightImg = document.createElement("image");
      rightImg.className = "sidebar-tab-right-img";
      rightTop.appendChild(rightImg);
      let rightLine = document.createElement("vbox");
      rightLine.className = "sidebar-tab-right-line";
      rightLine.setAttribute("flex", "1");
      rightTop.appendChild(rightLine);
      rightBox.appendChild(rightTop);
      let rightBtm = document.createElement("box");
      rightBtm.className = "sidebar-tab-right-btm";
      rightBtm.setAttribute("flex", "1");
      rightBox.appendChild(rightBtm);
      header.appendChild(rightBox);
      let texture = document.createElement("box");
      texture.className = "sidebar-tab-texture";
      header.appendChild(texture);
      header.addEventListener("click", function(aEvent) {
        if (aEvent.button == 0) {
          toggleSidebar(id, true);
        }
      }, false);
      bottom.appendChild(header);
    }
  },

  update: function() {
    let box = document.getElementById("sidebar-box");
    let current = box.getAttribute("sidebarcommand");
    if (current) {
      box.setAttribute("darkside-lastpanel", current);
      document.persist("sidebar-box", "darkside-lastpanel");
    }
    let shown = !box.hidden && !!current;
    let mySidebar = document.getElementById("viewMySidebar");
    if (shown) {
      mySidebar.setAttribute("checked", "true");
    } else {
      mySidebar.removeAttribute("checked");
    }
    let panels = this.PANELS;
    let top = document.getElementById("sidebar-panels-top");
    let bottom = document.getElementById("sidebar-panels-bottom");
    let headers = Array.slice(top.childNodes).concat(Array.slice(bottom.childNodes));
    let index = panels.indexOf(current);
    for (let header of headers) {
      let i = panels.indexOf(header.getAttribute("panel"));
      header.setAttribute("selected", i == index);
      (index >= 0 && i <= index ? top : bottom).appendChild(header);
    }
    // keep the stacking order of the panels
    for (let parent of [top, bottom]) {
      let sorted = Array.slice(parent.childNodes).sort((a, b) =>
        panels.indexOf(a.getAttribute("panel")) -
        panels.indexOf(b.getAttribute("panel")));
      for (let header of sorted) {
        parent.appendChild(header);
      }
    }
  },

  // F9, View > Show/Hide > My Sidebar and the tab on the Personal Toolbar
  toggle: function() {
    let box = document.getElementById("sidebar-box");
    if (!box.hidden && box.getAttribute("sidebarcommand")) {
      toggleSidebar();
      return;
    }
    let panels = this.PANELS;
    let panel = box.getAttribute("darkside-lastpanel");
    if (panels.indexOf(panel) < 0) {
      panel = panels.length ? panels[0] : "viewSearchSidebar";
    }
    toggleSidebar(panel, true);
  },

  // The Tabs menu, as in Mozilla 1.4: the tabs in My Sidebar, each with a
  // check mark while it shows, then Customize My Sidebar.
  fillTabsMenu: function(aPopup) {
    while (aPopup.hasChildNodes()) {
      aPopup.removeChild(aPopup.lastChild);
    }
    let hidden = this.hiddenPanels;
    for (let id of this.panels) {
      if (!document.getElementById(id)) {
        continue;
      }
      let item = document.createElement("menuitem");
      item.setAttribute("type", "checkbox");
      item.setAttribute("label", this.title(id));
      if (hidden.indexOf(id) < 0) {
        item.setAttribute("checked", "true");
      }
      item.addEventListener("command", () => this.setHidden(id, hidden.indexOf(id) < 0), false);
      aPopup.appendChild(item);
    }
    if (aPopup.hasChildNodes()) {
      aPopup.appendChild(document.createElement("menuseparator"));
    }
    let customize = document.createElement("menuitem");
    customize.setAttribute("label", aPopup.getAttribute("customizelabel"));
    customize.setAttribute("accesskey", aPopup.getAttribute("customizeaccesskey"));
    customize.addEventListener("command", () => this.customize(), false);
    aPopup.appendChild(customize);
  },

  setHidden: function(aId, aHide) {
    let hidden = this.hiddenPanels.filter(id => id != aId);
    if (aHide) {
      hidden.push(aId);
    }
    this.setPanels(this.panels, hidden);
    // a tab turned back on comes to the front
    if (!aHide) {
      toggleSidebar(aId, true);
    }
  },

  // right-click on a tab's title
  fillTabContext: function(aPopup) {
    let header = document.popupNode;
    while (header && !header.hasAttribute("panel")) {
      header = header.parentNode;
    }
    if (!header) {
      return false;
    }
    aPopup.setAttribute("panel", header.getAttribute("panel"));
    return true;
  },

  hideTab: function(aPopup) {
    this.setHidden(aPopup.getAttribute("panel"), true);
  },

  reloadTab: function(aPopup) {
    let id = aPopup.getAttribute("panel");
    let box = document.getElementById("sidebar-box");
    if (box.getAttribute("sidebarcommand") == id) {
      let sidebar = document.getElementById("sidebar");
      if (sidebar.webNavigation) {
        sidebar.webNavigation.reload(Ci.nsIWebNavigation.LOAD_FLAGS_NONE);
      }
    } else {
      toggleSidebar(id, true);
    }
  },

  customize: function() {
    let win = Services.wm.getMostRecentWindow("darkside:customizesidebar");
    if (win) {
      win.focus();
      return;
    }
    let available = this.AVAILABLE.filter(id => document.getElementById(id))
                                  .map(id => ({ id: id, title: this.title(id) }));
    window.openDialog("chrome://browser/content/darkside-customize-sidebar.xul",
                      "_blank", "chrome,titlebar,dialog,centerscreen,resizable",
                      { available: available, panels: this.panels,
                        hidden: this.hiddenPanels });
  }
};

/**
 * Component bar (left end of the status bar) and Window menu: the parts of
 * the suite. Navigator only, for now.
 */
// Edit > Find in This Page..., as in Netscape 7 and Mozilla 1.4: the Find
// dialog, and Find Again (Ctrl+G, F3) with what it last looked for. With
// browser.findbar.enabled true, the find bar does both instead.
var DarksideFind = {
  get useDialog() {
    return !Services.prefs.getBoolPref("browser.findbar.enabled", false);
  },

  // what the Find dialog searches: the page in the current tab, starting in
  // the frame that has the focus
  _findData: function() {
    let browser = gBrowser.selectedBrowser;
    return {
      browser: browser,
      window: window,
      get webBrowserFind() {
        return this.browser.webBrowserFind;
      },
      init: function() {
        let root = this.browser.contentWindow;
        let current = document.commandDispatcher.focusedWindow;
        if (!current || current == window || current.top != root) {
          current = root;
        }
        let find = this.webBrowserFind;
        let frames = find.QueryInterface(Ci.nsIWebBrowserFindInFrames);
        frames.rootSearchFrame = root;
        frames.currentSearchFrame = current;
        find.searchFrames = true;
      }
    };
  },

  find: function() {
    if (!this.useDialog) {
      gFindBar.onFindCommand();
      return;
    }
    if (window.findDialog && !window.findDialog.closed) {
      window.findDialog.focus();
      return;
    }
    let data = this._findData();
    data.init();
    window.findDialog = window.openDialog("chrome://global/content/finddialog.xul",
                                          "_blank", "chrome,resizable=no,dependent=yes",
                                          data);
  },

  findAgain: function(aReverse) {
    if (!this.useDialog) {
      gFindBar.onFindAgainCommand(aReverse);
      return;
    }
    let findService = Cc["@mozilla.org/find/find_service;1"]
                        .getService(Ci.nsIFindService);
    if (!findService.searchString) {
      this.find();
      return;
    }
    let data = this._findData();
    data.init();
    let find = data.webBrowserFind;
    find.searchString = findService.searchString;
    find.matchCase = findService.matchCase;
    find.wrapFind = findService.wrapFind;
    find.entireWord = findService.entireWord;
    find.findBackwards = findService.findBackwards ^ aReverse;
    let found = find.findNext();
    find.findBackwards = findService.findBackwards;
    if (!found) {
      let bundle = Services.strings.createBundle(
        "chrome://global/locale/finddialog.properties");
      Services.prompt.alert(window, bundle.GetStringFromName("notFoundTitle"),
                            bundle.GetStringFromName("notFoundWarning"));
    }
  }
};

// Tools > Cookie, Image, Popup and Password Manager, as in Mozilla 1.4:
// what the site in the current tab may do, and the managers' windows
var DarksideManagers = {
  _currentURI: function() {
    let uri = gBrowser.currentURI;
    if (!uri || !/^(https?|ftp)$/.test(uri.scheme)) {
      return null;
    }
    return uri;
  },

  updateMenu: function(aPopup, aType) {
    let uri = this._currentURI();
    let perm = uri ? Services.perms.testExactPermission(uri, aType)
                   : Ci.nsIPermissionManager.UNKNOWN_ACTION;
    let current = "default";
    if (perm == Ci.nsIPermissionManager.DENY_ACTION) {
      current = "block";
    } else if (perm == Ci.nsIPermissionManager.ALLOW_ACTION) {
      current = "allow";
    } else if (aType == "cookie" && perm == Ci.nsICookiePermission.ACCESS_SESSION) {
      current = "session";
    }
    for (let item of aPopup.querySelectorAll("menuitem[action]")) {
      let action = item.getAttribute("action");
      if (action == "manage") {
        continue;
      }
      if (action == "toggleBlocking") {
        item.setAttribute("checked",
          Services.prefs.getBoolPref("dom.disable_open_during_load", true));
        continue;
      }
      item.setAttribute("disabled", !uri);
      item.setAttribute("checked", action == current);
    }
  },

  onMenuCommand: function(aEvent, aType) {
    let action = aEvent.target.getAttribute("action");
    if (action == "manage") {
      this.openManager(aType);
      return;
    }
    if (action == "logout") {
      Cc["@mozilla.org/security/sdr;1"]
        .getService(Ci.nsISecretDecoderRing).logoutAndTeardown();
      return;
    }
    if (action == "toggleBlocking") {
      Services.prefs.setBoolPref("dom.disable_open_during_load",
        !Services.prefs.getBoolPref("dom.disable_open_during_load", true));
      return;
    }
    let uri = this._currentURI();
    if (!uri) {
      return;
    }
    switch (action) {
      case "block":
        Services.perms.add(uri, aType, Ci.nsIPermissionManager.DENY_ACTION);
        break;
      case "allow":
        Services.perms.add(uri, aType, Ci.nsIPermissionManager.ALLOW_ACTION);
        break;
      case "session":
        Services.perms.add(uri, aType, Ci.nsICookiePermission.ACCESS_SESSION);
        break;
      case "default":
        Services.perms.remove(uri, aType);
        break;
    }
  },

  openManager: function(aType) {
    let windows = Services.wm.getEnumerator("Darkside:Manager");
    while (windows.hasMoreElements()) {
      let win = windows.getNext();
      if (win.ManagerWindow && win.ManagerWindow.kind == aType) {
        win.focus();
        return;
      }
    }
    let arg = Cc["@mozilla.org/supports-string;1"]
                .createInstance(Ci.nsISupportsString);
    arg.data = aType;
    Services.ww.openWindow(window, "chrome://browser/content/darksideManagers.xul",
                           "_blank", "chrome,resizable,centerscreen,dialog=no", arg);
  }
};

// View > Text Zoom, as in Mozilla 1.4: Larger, Smaller, fixed sizes and
// Other... (the suite's zoom dialog). The menu is called Zoom instead when
// "Zoom Text Only" is unchecked and whole pages zoom.
var DarksideZoom = {
  updateMenu: function(aMenu) {
    let current = Math.round(ZoomManager.zoom * 100);
    let popup = aMenu.firstChild;
    let standard = false;
    for (let item of popup.querySelectorAll("menuitem[zoom]")) {
      let value = item.getAttribute("zoom");
      if (value == "other") {
        continue;
      }
      if (parseInt(value) == current) {
        item.setAttribute("checked", "true");
        standard = true;
      } else {
        item.removeAttribute("checked");
      }
    }
    let other = document.getElementById("menu_zoomOther");
    let template = other.getAttribute("otherlabel");
    other.setAttribute("label", standard ? template.replace(" (%S%)", "")
                                         : template.replace("%S", current));
    if (standard) {
      other.removeAttribute("checked");
    } else {
      other.setAttribute("checked", "true");
    }
  },

  onCommand: function(aEvent) {
    let value = aEvent.target.getAttribute("zoom");
    if (!value) {
      return; // Larger, Smaller and Zoom Text Only have commands of their own
    }
    if (value == "other") {
      let o = { value: Math.round(ZoomManager.zoom * 100),
                zoomMin: Math.round(ZoomManager.MIN * 100),
                zoomMax: Math.round(ZoomManager.MAX * 100) };
      window.openDialog("chrome://communicator/content/askViewZoom.xul",
                        "", "chrome,modal,centerscreen", o);
      if (!o.zoomOK) {
        return;
      }
      value = o.value;
    }
    if (value == 100) {
      FullZoom.reset();
    } else {
      FullZoom.setZoom(value / 100);
    }
  },

  // the menu's name follows "Zoom Text Only"
  updateLabel: function() {
    let menu = document.getElementById("viewFullZoomMenu");
    if (menu) {
      menu.setAttribute("label", menu.getAttribute(
        ZoomManager.useFullZoom ? "fulllabel" : "textlabel"));
    }
  },

  toggle: function() {
    ZoomManager.toggleZoom();
    this.updateLabel();
  }
};

// View > Apply Theme, as in Netscape 7: the installed themes as radio
// items; picking one applies it at the next restart.
var DarksideThemes = {
  fillMenu: function(aPopup) {
    let sep = document.getElementById("applyThemeSeparator");
    while (sep.nextSibling) {
      sep.nextSibling.remove();
    }
    AddonManager.getAddonsByTypes(["theme"], function(aThemes) {
      // Modern and Classic first, in Netscape 7's order, then the rest
      const builtIn = ["modern@darkside", "classic@darkside"];
      let rank = t => (builtIn.indexOf(t.id) + 1) || builtIn.length + 1;
      aThemes.sort((a, b) => (rank(a) - rank(b)) || a.name.localeCompare(b.name));
      for (let theme of aThemes) {
        let item = document.createElement("menuitem");
        item.setAttribute("type", "radio");
        item.setAttribute("name", "applyTheme");
        item.setAttribute("label", theme.name);
        item.setAttribute("themeid", theme.id);
        // the theme that will be in use after a restart is the checked one;
        // exactly one theme is not user-disabled
        if (!theme.userDisabled) {
          item.setAttribute("checked", "true");
        }
        aPopup.appendChild(item);
      }
    });
  },

  onCommand: function(aEvent) {
    let id = aEvent.target.getAttribute("themeid");
    if (!id) {
      return;
    }
    AddonManager.getAddonByID(id, function(aTheme) {
      if (!aTheme || (aTheme.isActive && !aTheme.userDisabled)) {
        return;
      }
      aTheme.userDisabled = false;
      if (!(aTheme.pendingOperations & AddonManager.PENDING_ENABLE)) {
        return; // applied at once
      }
      let menu = document.getElementById("applyThemeMenu");
      let ps = Services.prompt;
      let flags = ps.BUTTON_POS_0 * ps.BUTTON_TITLE_IS_STRING +
                  ps.BUTTON_POS_1 * ps.BUTTON_TITLE_IS_STRING +
                  ps.BUTTON_POS_0_DEFAULT;
      let button = ps.confirmEx(window, menu.getAttribute("restarttitle"),
                                menu.getAttribute("restarttext"), flags,
                                menu.getAttribute("restartnow"),
                                menu.getAttribute("restartlater"),
                                null, null, {});
      if (button == 0) {
        DarksideThemes._restart();
      }
    });
  },

  _restart: function() {
    let cancel = Cc["@mozilla.org/supports-PRBool;1"]
                   .createInstance(Ci.nsISupportsPRBool);
    Services.obs.notifyObservers(cancel, "quit-application-requested", "restart");
    if (cancel.data) {
      return;
    }
    Services.startup.quit(Ci.nsIAppStartup.eAttemptQuit |
                          Ci.nsIAppStartup.eRestart);
  }
};

var DarksideComponents = {
  // Mozilla Suite's toNavigator()/toMessengerWindow(): bring the most recent
  // window of a component forward; from a window of that component, cycle to
  // the next one; with only one of them open, open a new one (Navigator) or
  // keep it (the others, which are single-window).
  _cycleOrOpen: function(aType, aOpen, aOpenAnother) {
    let topOfType = Services.wm.getMostRecentWindow(aType);
    let top = Services.wm.getMostRecentWindow(null);
    if (!topOfType) {
      aOpen();
      return;
    }
    if (topOfType != top) {
      topOfType.focus();
      return;
    }
    let wins = [];
    let e = Services.wm.getEnumerator(aType);
    while (e.hasMoreElements()) {
      wins.push(e.getNext());
    }
    if (wins.length < 2) {
      if (aOpenAnother) {
        aOpen();
      }
      return;
    }
    let i = wins.indexOf(top);
    wins[(i + 1) % wins.length].focus();
  },

  // The window features the suite windows use (toOpenWindowByType). With
  // "chrome,all" and no parent window, a component window could come up
  // with its menu bar, toolbars and status bar hidden.
  FEATURES: "chrome,extrachrome,menubar,resizable,scrollbars,status,toolbar,dialog=no",

  // Tools > Switch Profile: the suite's profile dialog, which restarts
  // Darkside in the profile chosen
  switchProfile: function() {
    let win = Services.wm.getMostRecentWindow("mozilla:profileSelection");
    if (win) {
      win.focus();
      return;
    }
    let params = Cc["@mozilla.org/embedcomp/dialogparam;1"]
                   .createInstance(Ci.nsIDialogParamBlock);
    params.SetNumberStrings(1);
    params.SetString(0, "menu");
    window.openDialog("chrome://communicator/content/profile/profileSelection.xul",
                      "", "centerscreen,chrome,titlebar", params);
  },

  openNavigator: function() {
    this._cycleOrOpen("navigator:browser", () => OpenBrowserWindow(), true);
  },

  // Mail & Newsgroups (Ctrl+2) and Address Book (Ctrl+5), when built
  openMail: function() {
    this._cycleOrOpen("mail:3pane", function() {
      window.openDialog("chrome://messenger/content/messenger.xul",
                        "_blank", DarksideComponents.FEATURES);
    }, false);
  },

  // Composer (Ctrl+4), File > New > Composer Page and File > Edit Page
  _newComposer: function(aURL) {
    window.openDialog("chrome://editor/content", "_blank",
                      this.FEATURES, aURL || "about:blank");
  },

  openComposer: function() {
    this._cycleOrOpen("composer:html", () => this._newComposer(), false);
  },

  newMessage: function() {
    let msgComposeService = Cc["@mozilla.org/messengercompose;1"]
                              .getService(Ci.nsIMsgComposeService);
    msgComposeService.OpenComposeWindow(null, null, null,
                                        Ci.nsIMsgCompType.New,
                                        Ci.nsIMsgCompFormat.Default,
                                        null, null);
  },

  newComposerPage: function() {
    this._newComposer();
  },

  editPage: function() {
    let uri = gBrowser.currentURI;
    let url = uri && !uri.schemeIs("about") ? uri.spec : "about:blank";
    this._newComposer(url.replace(/^view-source:/, "").replace(/#.*/, ""));
  },

  // The throbber: the Darkside home page, as Netscape 7's went to
  // Netscape.com. A middle click opens it in a new tab.
  clickThrobber: function(aEvent) {
    if (aEvent.button > 1) {
      return;
    }
    let url = Services.prefs.getCharPref("app.vendorURL", "");
    if (url) {
      openUILinkIn(url, whereToOpenLink(aEvent, false, true));
    }
  },

  openAddressBook: function() {
    this._cycleOrOpen("mail:addressbook", function() {
      window.openDialog("chrome://messenger/content/addressbook/addressbook.xul",
                        "_blank", DarksideComponents.FEATURES);
    }, false);
  },

  // IRC Chat (Ctrl+3), when built
  openIRC: function() {
    this._cycleOrOpen("irc:ambassador", function() {
      window.openDialog("chrome://ambassador/content/ambassador.xul",
                        "_blank", DarksideComponents.FEATURES);
    }, false);
  },

  fillWindowMenu: function(aPopup) {
    let sep = document.getElementById("windowMenuWindowsSeparator");
    while (sep.nextSibling) {
      aPopup.removeChild(sep.nextSibling);
    }
    let windows = Services.wm.getEnumerator(null);
    let n = 0;
    while (windows.hasMoreElements()) {
      let win = windows.getNext();
      if (win.closed || !win.document.documentElement ||
          win.document.documentElement.getAttribute("windowtype") == "navigator:hidden") {
        continue;
      }
      n++;
      let item = document.createElement("menuitem");
      item.setAttribute("type", "radio");
      item.setAttribute("label", (n < 10 ? n + " " : "") + win.document.title);
      if (n < 10) {
        item.setAttribute("accesskey", n);
      }
      if (win == window) {
        item.setAttribute("checked", "true");
      }
      item.addEventListener("command", function() { win.focus(); }, false);
      aPopup.appendChild(item);
    }
    sep.hidden = n == 0;
  }
};

// Appearance > "Show toolbars as" (browser.chrome.toolbar_style, shared
// with the other suite windows): 0 pictures only, 1 text only, 2 both.
// The themes decide how the big navigation buttons look in each mode.
// Customize Toolbar's "Show" setting writes it back, so the two agree.
var DarksideToolbarStyle = {
  PREF: "browser.chrome.toolbar_style",
  MODES: ["icons", "text", "full"],

  init: function() {
    this.apply();
    Services.prefs.addObserver(this.PREF, this, false);
    window.addEventListener("unload", () => {
      Services.prefs.removeObserver(this.PREF, this);
    }, false);
    gNavToolbox.addEventListener("aftercustomization", () => {
      let mode = document.getElementById("nav-bar").getAttribute("mode");
      let index = this.MODES.indexOf(mode);
      if (index != -1 &&
          Services.prefs.getIntPref(this.PREF, 2) != index) {
        Services.prefs.setIntPref(this.PREF, index);
      }
    }, false);
  },

  apply: function() {
    let mode = this.MODES[Services.prefs.getIntPref(this.PREF, 2)];
    if (!mode) {
      return;
    }
    let toolbox = gNavToolbox;
    toolbox.setAttribute("mode", mode);
    document.persist(toolbox.id, "mode");
    for (let toolbar of toolbox.childNodes) {
      if (toolbar.localName == "toolbar" &&
          toolbar.getAttribute("customizable") == "true" &&
          toolbar.getAttribute("lockmode") != "true" &&
          toolbar.getAttribute("type") != "menubar" &&
          toolbar.id != "PersonalToolbar" &&
          toolbar.getAttribute("mode") != mode) {
        toolbar.setAttribute("mode", mode);
        document.persist(toolbar.id, "mode");
      }
    }
  },

  observe: function(aSubject, aTopic, aData) {
    if (aTopic == "nsPref:changed") {
      this.apply();
    }
  }
};

function DarksideDelayedStartup() {
  // Windows 9x and NT 4 (version 4.x) can't draw see-through windows, so arrow
  // panels (add-on install balloons, the bookmark panel and the like) are
  // drawn as plain boxes there (browser.css).
  try {
    if (/^4\./.test(Services.sysinfo.getProperty("version"))) {
      document.documentElement.setAttribute("darkside-win9x", "true");
    }
  } catch (e) {
    Cu.reportError(e);
  }
  try {
    DarksideToolbarStyle.init();
  } catch (e) {
    Cu.reportError(e);
  }
  try {
    Cu.import("resource:///modules/DarksideConsoleLog.jsm", {}).DarksideConsoleLog.init();
  } catch (e) {
    Cu.reportError(e);
  }
  try {
    DarksideGrippy.init();
  } catch (e) {
    Cu.reportError(e);
  }
  try {
    DarksideSidebar.init();
  } catch (e) {
    Cu.reportError(e);
  }
}
