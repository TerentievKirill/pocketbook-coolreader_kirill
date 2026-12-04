// Exercise the PocketBook event handler without opening an InkView session.
#define main cr3_application_main
#include "../cr3gui/src/cr3pocketbook.cpp"
#undef main

#include <chrono>
#include <map>
#include <vector>

#define CHECK(condition) do { if (!(condition)) { \
    std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); std::exit(1); \
} } while (0)

using Clock = std::chrono::steady_clock;
static Clock::time_point releaseTime;
static double firstSubmissionMs;
static int nowMs;
static int panelOrientation = ROTATE0;
static int globalOrientation = -1;
static int fullUpdates, softUpdates, pageEvents, pointLookups;
static int noMatchMessages;
static iv_keyboardhandler keyboardCallback;
static bool active = true;
static std::map<iv_timerproc, int> timers;

static void recordRefresh(int &count)
{
    ++count;
    if (releaseTime != Clock::time_point{} && firstSubmissionMs < 0)
        firstSubmissionMs = std::chrono::duration<double, std::milli>(Clock::now() - releaseTime).count();
}

extern "C" {
int GetOrientation() { return panelOrientation; }
void SetOrientation(int angle) { panelOrientation = angle; }
int GetGlobalOrientation() { return globalOrientation; }
void SetGlobalOrientation(int angle) { globalOrientation = angle; }
int ScreenWidth() { return panelOrientation == ROTATE90 || panelOrientation == ROTATE270 ? 1448 : 1072; }
int ScreenHeight() { return ScreenWidth() == 1072 ? 1448 : 1072; }
int IsTaskActive() { return active; }
int QueryTouchpanel() { return 1; }
int GetFrontlightEnabled() { return 0; }
int GetFrontlightState() { return 0; }
int GetBatteryPower() { return 100; }
int IsCharging() { return 0; }
int GetPanelType() { return PANEL_DISABLED; }
iv_handler GetEventHandler() { return main_handler; }
void SetAutoPowerOff(bool) {}
void SetWeakTimer(const char *, iv_timerproc callback, int delay) { timers[callback] = nowMs + delay; }
void SetHardTimer(const char *, iv_timerproc callback, int delay) { timers[callback] = nowMs + delay; }
void ClearTimer(iv_timerproc callback) { timers.erase(callback); }
void SendEvent(iv_handler callback, int type, int a, int b) {
    if (type == EVT_NEXTPAGE || type == EVT_PREVPAGE)
        ++pageEvents;
    callback(type, a, b);
}
void Stretch(const unsigned char *, int, int, int, int, int, int, int, int, int) {}
void FullUpdate() { recordRefresh(fullUpdates); }
void SoftUpdate() { recordRefresh(softUpdates); }
void PartialUpdate(int, int, int, int) { SoftUpdate(); }
void PartialUpdateBW(int, int, int, int) { SoftUpdate(); }
void BookReady(const char *) {}
void OpenKeyboard(const char *, char *, int, int, iv_keyboardhandler callback) { keyboardCallback = callback; }
int IsKeyboardOpened() { return keyboardCallback != nullptr; }
void GetKeyboardRect(irect *rect) { *rect = irect{}; }
void Message(int, const char *, const char *text, int) {
    if (std::strcmp(text, "@No_more_matches") == 0)
        ++noMatchMessages;
}
iconfig *OpenConfig(const char *, iconfigedit *) { return nullptr; }
void CloseConfig(iconfig *) {}
int ReadInt(iconfig *, const char *, int fallback) { return fallback; }
const char *ReadString(iconfig *, const char *, const char *fallback) { return fallback; }

// The ARM regression link uses --wrap for this entry point.
ldomXPointer __real__ZN9LVDocView14getNodeByPointE7lvPointb(LVDocView *, lvPoint, bool);
ldomXPointer __wrap__ZN9LVDocView14getNodeByPointE7lvPointb(LVDocView *view, lvPoint point, bool strict) {
    ++pointLookups;
    return __real__ZN9LVDocView14getNodeByPointE7lvPointb(view, point, strict);
}
}

static void advanceRotation(int time)
{
    nowMs = time;
    auto timer = timers.find(paused_rotate_timer);
    if (timer != timers.end() && timer->second <= nowMs) {
        timers.erase(timer);
        paused_rotate_timer();
    }
}

static void checkPageTurns(CRPocketBookWindowManager &wm, LVDocView &view)
{
    const int first = view.getCurPage();
    const int y = wm.getScreen()->getHeight() / 2;
    const int x = wm.getScreen()->getWidth() - 150;
    std::vector<double> samples;
    int startFull = fullUpdates;
    int startSoft = softUpdates;
    int startLookups = pointLookups;
    // Keep the selected full-refresh interval across tap, swipe and boundary turns.
    wm.getScreen()->setFullUpdateInterval(3);
    for (int i = 0; i < 12; ++i) {
        int before = fullUpdates + softUpdates;
        main_handler(EVT_POINTERDOWN, x, y);
        CHECK(fullUpdates + softUpdates == before);
        firstSubmissionMs = -1;
        releaseTime = Clock::now();
        main_handler(EVT_POINTERUP, x, y);
        releaseTime = {};
        CHECK(firstSubmissionMs >= 0);
        samples.push_back(firstSubmissionMs);
        CHECK(fullUpdates + softUpdates == before + 1);
        CHECK(view.getCurPage() == first + i + 1);
    }
    std::sort(samples.begin(), samples.end());
    printf("12 taps: release-to-refresh median %.2f ms, p95 %.2f ms, full %d, soft %d, point lookups %d\n",
           (samples[5] + samples[6]) / 2, samples[10], fullUpdates - startFull,
           softUpdates - startSoft, pointLookups - startLookups);
    CHECK(fullUpdates == startFull + 4 && softUpdates == startSoft + 8);
    // The fork checks every short tap for an EPUB hyperlink before acting on
    // a tap-zone command. Keep exactly one DOM lookup per tap (no duplicates).
    CHECK(pointLookups == startLookups + 12);

    const int before = fullUpdates + softUpdates;
    const int events = pageEvents;
    main_handler(EVT_POINTERDOWN, 150, y);
    main_handler(EVT_POINTERUP, x, y);
    CHECK(view.getCurPage() == first + 11);
    CHECK(fullUpdates + softUpdates == before + 1);
    CHECK(pageEvents == events);

    CHECK(view.goToPage(0));
    main_win->setDirty();
    wm.update(false);
    const int firstPageUpdates = fullUpdates + softUpdates;
    main_handler(EVT_POINTERDOWN, 150, y);
    main_handler(EVT_POINTERUP, 150, y);
    CHECK(view.getCurPage() == 0 && fullUpdates + softUpdates == firstPageUpdates);
}

static void checkRotation(CRPocketBookWindowManager &wm, CRPocketBookDocView &reader)
{
    reader.getProps()->setInt(PROP_POCKETBOOK_ROTATE_MODE, PB_ROTATE_MODE_360);
    const int before = fullUpdates;
    const int softBefore = softUpdates;
    main_handler(EVT_ORIENTATION, ROTATE90, 0);
    advanceRotation(300);
    main_handler(EVT_ORIENTATION, ROTATE90, 0);
    advanceRotation(399);
    CHECK(panelOrientation == ROTATE0 && fullUpdates == before);
    advanceRotation(400);
    CHECK(panelOrientation == ROTATE90 && wm.getScreen()->getWidth() == 1448);
    wm.processPostedEvents();
    CHECK(fullUpdates == before + 1 && softUpdates == softBefore);
    puts("Repeated landscape event at 300 ms: rotation at 400 ms, one full refresh");

    const int rotated = fullUpdates;
    main_handler(EVT_ORIENTATION, ROTATE0, 0);
    advanceRotation(799);
    main_handler(EVT_ORIENTATION, ROTATE90, 0);
    advanceRotation(800);
    CHECK(panelOrientation == ROTATE90 && fullUpdates == rotated);

    main_handler(EVT_ORIENTATION, ROTATE0, 0);
    advanceRotation(1000);
    main_handler(EVT_ORIENTATION, ROTATE180, 0);
    advanceRotation(1200);
    CHECK(panelOrientation == ROTATE90 && fullUpdates == rotated);
    active = false;
    advanceRotation(1400);
    active = true;
    CHECK(panelOrientation == ROTATE90 && fullUpdates == rotated);

    main_handler(EVT_ORIENTATION, ROTATE0, 0);
    reader.covered();
    advanceRotation(1800);
    CHECK(panelOrientation == ROTATE90 && fullUpdates == rotated);
    CHECK(timers.count(paused_rotate_timer) == 0);
    puts("Canceled rotations for transient and superseded orientations, inactive task and covered reader");

    const int submissions = fullUpdates + softUpdates;
    main_handler(EVT_ORIENTATION, ROTATE270, 0);
    CHECK(panelOrientation == ROTATE270 && wm.getScreen()->getWidth() == 1448);
    wm.processPostedEvents();
    CHECK(fullUpdates + softUpdates == submissions + 1);
}

static double submitSearch(CRPocketBookDocView &reader, const char *query)
{
    CHECK(reader.onCommand(MCMD_SEARCH, 0));
    CHECK(keyboardCallback);
    auto callback = keyboardCallback;
    keyboardCallback = nullptr;
    char text[64];
    std::snprintf(text, sizeof(text), "%s", query);
    const auto start = Clock::now();
    callback(text);
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

static bool searchPending()
{
    return timers.count(CRPocketBookSearchWindow::searchTimer) != 0;
}

static int finishSearch(double *longestPendingSlice = nullptr)
{
    int slices = 0;
    while (searchPending()) {
        CHECK(++slices < 1500);
        auto timer = timers.find(CRPocketBookSearchWindow::searchTimer);
        nowMs = timer->second;
        timers.erase(timer);
        const int submissions = fullUpdates + softUpdates;
        const auto start = Clock::now();
        CRPocketBookSearchWindow::searchTimer();
        if (searchPending()) {
            CHECK(fullUpdates + softUpdates == submissions);
            if (longestPendingSlice)
                *longestPendingSlice = std::max(*longestPendingSlice,
                    std::chrono::duration<double, std::milli>(Clock::now() - start).count());
        }
    }
    return slices;
}

static void tapSearchButton(int index)
{
    auto *window = CRPocketBookSearchWindow::top();
    CHECK(window);
    const lvRect bar = window->getRect();
    const int x = bar.left + bar.width() * (2 * index + 1) / 6;
    const int y = bar.top + bar.height() / 2;
    main_handler(EVT_POINTERDOWN, x, y);
    main_handler(EVT_POINTERUP, x, y);
}

static void checkSearch(CRPocketBookWindowManager &wm, CRPocketBookDocView &reader, const char *epub)
{
    auto &view = *reader.getDocView();
    CHECK(view.LoadDocument(epub));
    CHECK(view.getDocFormat() == doc_format_epub);
    reader.setDirty();
    wm.update(true);
    CHECK(view.getPageCount() >= 500);
    const int startPage = view.getCurPage();
    const auto &highlights = view.getDocument()->getSelections();
    const double submission = submitSearch(reader, "absent from this EPUB");
    CHECK(searchPending() && CRPocketBookSearchWindow::top());
    CHECK(view.getCurPage() == startPage && highlights.empty());
    double longestPendingSlice = 0;
    const int missSlices = finishSearch(&longestPendingSlice);
    CHECK(missSlices > 1);
    CHECK(wm.getTopVisibleWindow() == &reader && noMatchMessages == 1);
    CHECK(view.getCurPage() == startPage && highlights.empty());

    submitSearch(reader, "absent from this EPUB");
    CHECK(searchPending());
    tapSearchButton(2); // Cancel while the original page is still displayed.
    CHECK(!searchPending() && wm.getTopVisibleWindow() == &reader);
    CRPocketBookSearchWindow::searchTimer(); // A stale timer must have no effect.
    CHECK(view.getCurPage() == startPage && highlights.empty() && noMatchMessages == 1);

    submitSearch(reader, "absent from this EPUB");
    CHECK(searchPending());
    main_handler(EVT_KEYPRESS, IV_KEY_BACK, 0);
    CHECK(!searchPending() && wm.getTopVisibleWindow() == &reader && noMatchMessages == 1);
    submitSearch(reader, "absent from this EPUB");
    CHECK(searchPending());
    main_handler(EVT_HIDE, 0, 0);
    CHECK(!searchPending() && wm.getTopVisibleWindow() == &reader && noMatchMessages == 1);
    submitSearch(reader, "absent from this EPUB");
    CHECK(searchPending());
    view.requestRender();
    CHECK(finishSearch() == 1); // The saved cursor belongs to the old layout.
    CHECK(wm.getTopVisibleWindow() == &reader && noMatchMessages == 1);

    submitSearch(reader, "search beacon");
    finishSearch();
    CHECK(CRPocketBookSearchWindow::top() && highlights.length() == 1);
    const int first = view.getCurPage();
    const auto firstMatch = highlights[0]->getStart();
    tapSearchButton(2); // Next, across the book.
    CHECK(searchPending() && view.getCurPage() == first && highlights.length() == 1);
    tapSearchButton(2); // Cancel the next-match scan, keeping the previous hit.
    CHECK(!searchPending() && CRPocketBookSearchWindow::top());
    CHECK(view.getCurPage() == first && highlights[0]->getStart() == firstMatch);
    tapSearchButton(2);
    CHECK(finishSearch() > 1);
    const int last = view.getCurPage();
    CHECK(last > first + 100 && highlights.length() == 1);
    tapSearchButton(0);
    CHECK(finishSearch() > 1);
    CHECK(view.getCurPage() == first && highlights[0]->getStart() == firstMatch);
    tapSearchButton(0); // Wrap backward from the first hit to the last.
    finishSearch();
    CHECK(view.getCurPage() == last && noMatchMessages == 1);
    tapSearchButton(1);
    CHECK(wm.getTopVisibleWindow() == &reader && highlights.empty());
    printf("%d-page EPUB: no-match submit %.2f ms with simulated keyboard and display, "
           "%d timer slices, longest pending slice %.2f ms. "
           "Touch/key cancellation, hide, reflow, forward/reverse and wrap passed.\n",
           view.getPageCount(), submission, missSlices, longestPendingSlice);
}

class TestDictionaryDialog : public CRPbDictionaryDialog {
public:
    using CRPbDictionaryDialog::CRPbDictionaryDialog;
    CRPbDictionaryView &dictionary() { return *_dictView; }
};

static void checkDictionaryScrolling(CRPocketBookWindowManager &wm, CRPocketBookDocView &reader)
{
    reader.getProps()->setString(PROP_POCKETBOOK_DICT, U"Test dictionary (StarDict)");
    reader.getProps()->setBool(PROP_POCKETBOOK_DICT_TOOLBAR, false);
    TestDictionaryDialog panel(&wm, &reader, lString8());
    auto &dictionary = panel.dictionary();
    lvRect bounds = wm.getScreen()->getRect();
    bounds.top = bounds.bottom - 330;
    dictionary.setRect(bounds);
    dictionary.reconfigure(0);
    dictionary.translate(U"anchor");
    dictionary.getDocView()->setFontSize(34);
    dictionary.draw();

    lvRect title, client;
    CHECK(dictionary.getTitleRect(title) && dictionary.getClientRect(client));
    const dictview::Header header(title, false, true);
    const int rows = dictview::Entries(client).count;
    CHECK(rows > 1 && rows < 8);
    const auto tap = [&](const lvRect &rect) {
        const int x = (rect.left + rect.right) / 2, y = (rect.top + rect.bottom) / 2;
        CHECK(!rect.isEmpty());
        CHECK(panel.onTouchEvent(x, y, CRTOUCH_DOWN));
        CHECK(panel.onTouchEvent(x, y, CRTOUCH_UP));
    };
    const auto swipe = [&](bool forward) {
        const int x = client.left + 40;
        const int top = client.top + 30, bottom = client.bottom - 30;
        CHECK(panel.onTouchEvent(x, forward ? bottom : top, CRTOUCH_DOWN));
        CHECK(panel.onTouchEvent(x, forward ? top : bottom, CRTOUCH_MOVE));
        CHECK(panel.onTouchEvent(x, forward ? top : bottom, CRTOUCH_UP));
    };
    auto &article = *dictionary.getDocView();
    CHECK(article.getPageMargins().right >= dictview::Scrollbar::gutterWidth);
    CHECK(article.getPageCount() > 1 && article.getCurPage() == 0);
    swipe(true);
    CHECK(article.getCurPage() == 1 && !dictionary.isArticleListActive());
    const dictview::Scrollbar secondPage(client, 1, article.getPageCount(), 1);
    tap(lvRect(secondPage.hitArea.left, client.top, secondPage.hitArea.right, secondPage.track.top));
    CHECK(article.getCurPage() == 0);
    const dictview::Scrollbar firstPage(client, 0, article.getPageCount(), 1);
    const int thumbX = (firstPage.thumb.left + firstPage.thumb.right) / 2;
    const int thumbY = (firstPage.thumb.top + firstPage.thumb.bottom) / 2;
    CHECK(panel.onTouchEvent(thumbX, thumbY, CRTOUCH_DOWN));
    CHECK(article.getCurPage() == 0);
    CHECK(panel.onTouchEvent(thumbX, firstPage.hitArea.bottom, CRTOUCH_MOVE));
    CHECK(panel.onTouchEvent(thumbX, firstPage.hitArea.bottom, CRTOUCH_UP));
    CHECK(article.getCurPage() == article.getPageCount() - 1);
    CHECK(!dictionary.hasCapturedTouch());

    const lvRect firstRow = dictview::Entries(client).row(0);
    const auto checkWord = [&](int index) {
        char expected[16];
        std::snprintf(expected, sizeof(expected), "word%02d", index);
        CHECK(!dictionary.isArticleListActive());
        CHECK(article.getDocument()->getRootNode()->getText().startsWith(Utf8ToUnicode(expected)));
    };
    tap(header.buttons[PB_DICT_ARTICLE_LIST]);
    CHECK(dictionary.isArticleListActive());
    swipe(true);
    tap(firstRow);
    checkWord(rows - 1);

    dictionary.translate(U"anchor");
    tap(header.buttons[PB_DICT_ARTICLE_LIST]);
    CHECK(panel.onCommand(DCMD_PAGEDOWN, 0));
    const dictview::Scrollbar entries(client, true, true);
    tap(lvRect(entries.hitArea.left, client.top, entries.hitArea.right, entries.track.top));
    tap(firstRow);
    CHECK(!dictionary.isArticleListActive());
    CHECK(article.getDocument()->getRootNode()->getText().startsWith(U"anchor"));

    const auto dragScrollbar = [&](const dictview::Scrollbar &bar, int targetY) {
        const int x = (bar.thumb.left + bar.thumb.right) / 2;
        const int y = (bar.thumb.top + bar.thumb.bottom) / 2;
        CHECK(panel.onTouchEvent(x, y, CRTOUCH_DOWN));
        CHECK(panel.onTouchEvent(x, targetY, CRTOUCH_MOVE));
        CHECK(panel.onTouchEvent(x, targetY, CRTOUCH_UP));
        CHECK(!dictionary.hasCapturedTouch());
    };
    tap(header.buttons[PB_DICT_ARTICLE_LIST]);
    const dictview::Scrollbar firstEntries(client, false, true);
    dragScrollbar(firstEntries, firstEntries.track.bottom);
    tap(firstRow);
    checkWord(rows - 1);

    dictionary.translate(U"word");
    CHECK(dictionary.isArticleListActive());
    const dictview::Scrollbar suggestions(client, 0, 8, rows);
    dragScrollbar(suggestions, suggestions.hitArea.bottom);
    tap(firstRow);
    checkWord((8 - 1) / rows * rows);

    dictionary.translate(U"word");
    const dictview::Scrollbar secondSuggestions(client, rows, 8, rows);
    tap(secondSuggestions.thumb);
    swipe(false);
    tap(firstRow);
    checkWord(0);
    puts("PASS: definition scrolling, entry browsing, and suggestion scrolling open the expected words");
}

int main(int argc, char **argv)
{
    CHECK(argc == 5);
    InitFontManager(lString8());
    CHECK(fontMan->RegisterFont(lString8(argv[1])));
    auto *wm = new CRPocketBookWindowManager(1072, 1448, 8);
    CHECK(wm->loadSkin(lString32(argv[2])));
    char bookName[] = "reader-input.fb2";
    pbGlobals = new CRPocketBookGlobals(bookName);
    auto *reader = new CRPocketBookDocView(wm, lString32());
    main_win = reader;
    main_win->setRect(wm->getScreen()->getRect());
    main_win->loadSettings(lString32());
    main_win->getProps()->setInt(PROP_CUSTOM_SYSTEM_THEME, 0);
    main_win->getDocView()->setCallback(nullptr);
    lString8 book("<FictionBook><body><section>");
    for (int i = 0; i < 600; ++i)
        book << "<p>Paragraph " << i << ". The next sentence makes each page look different.</p>";
    book << "</section></body></FictionBook>";
    auto &view = *main_win->getDocView();
    view.setDefaultFontFace(lString8("DejaVu Sans"));
    CHECK(view.LoadDocument(LVCreateStringStream(book), U"reader-input.fb2"));
    wm->activateWindow(main_win);
    need_save_cover = true;
    main_handler(EVT_SHOW, 0, 0);
    CHECK(fullUpdates == 1 && softUpdates == 0);
    puts("Showing the book submitted one full refresh");
    CHECK(view.getPageCount() >= 14);
    checkPageTurns(*wm, view);
    checkRotation(*wm, *reader);
    checkSearch(*wm, *reader, argv[3]);
    checkDictionaryScrolling(*wm, *reader);
    CHECK(view.LoadDocument(argv[4]));
    reader->setDirty();
    wm->update(true);
    auto *beforeContents = wm->getTopVisibleWindow();
    CHECK(beforeContents == reader);
    CHECK(reader->onCommand(PB_CMD_CONTENTS, 0));
    CHECK(dynamic_cast<CRTocMenu *>(wm->getTopVisibleWindow()));
    puts("A single named FB2 chapter opens PocketBook Contents");
    return 0;
}
