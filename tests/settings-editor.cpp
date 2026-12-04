#include "../cr3gui/src/settings.h"
#include "../cr3gui/src/reader_menu.h"
#include "../cr3gui/src/cr3pocketbook.h"
#include "../cr3gui/src/pb_ui_language.h"
#include "lvdocviewprops.h"
#include "cri18n.h"
#include "lvrend.h"
#include "testutil.h"
#include <inkview.h>
#include <cstdio>
#include <string>
#include <vector>
#undef CHECK
#define CHECK(condition) do { if (!(condition)) { std::fprintf(stderr,"%s:%d: %s\n",__FILE__,__LINE__,#condition); std::exit(1); } } while (0)

lString32 pbSkinFileName, openedCacheFile, currentCacheDir, crCurrentLang;
bool forcePartialBwUpdates=false, useDeveloperFeatures=false;
bool isGSensorSupported() { return true; }
bool canUseNewTouchToc() { return true; }
bool isFrontLightSupported() { return true; }
bool isTaskManagerSupported() { return true; }
void OTA_scheduleUpdate(const char *) {}
void OTA_showVersion() {}
CRMenu *pbCreateDictionaryDownloadsMenu(CRMenu *parent,int id) {
    return new CRMenu(parent->getWindowManager(),parent,id,"Dictionaries","",LVFontRef(),LVFontRef());
}
const char *getCommandName(int, int) { return "Action"; }
const char *getKeyName(int, int) { return "Key"; }

class TouchScreen : public CRGUIScreenBase {
public:
    TouchScreen() : CRGUIScreenBase(1072,1448,false) {
        _canvas=LVRef<LVDrawBuf>(createCanvas(1072,1448));
    }
    LVDrawBuf *createCanvas(int w,int h) { return new LVGrayDrawBuf(w,h,8); }
    void update(const lvRect &,bool) {}
    bool isTouchSupported() { return true; }
};
class Manager : public CRGUIWindowManager {
public:
    int applied=0, lastCommand=0, lastParam=0;
    Manager(CRGUIScreen *screen) : CRGUIWindowManager(screen) {}
    void postCommand(int command,int param=0) {
        if (command==MCMD_SETTINGS || command==DCMD_PAGEDOWN) { lastCommand=command; lastParam=param; }
        if (command==9000) ++applied;
        else CRGUIWindowManager::postCommand(command,param);
    }
};
static void preview(TouchScreen &screen,const std::string &path) {
    LVRef<LVDrawBuf> canvas=screen.getCanvas();
    FILE *f=fopen(path.c_str(),"wb");
    if (!f) { std::perror(path.c_str()); std::exit(1); }
    fprintf(f,"P5\n%d %d\n255\n",canvas->GetWidth(),canvas->GetHeight());
    for (int y=0;y<canvas->GetHeight();++y)
        for (int x=0;x<canvas->GetWidth();++x) fputc(canvas->GetPixel(x,y),f);
    fclose(f);
}
static CRSettingsMenu *makeMenu(Manager &wm,CRPropRef props) {
    lvRect rc=wm.getScreen()->getRect();
    CRGUIAcceleratorTableRef acc(new CRGUIAcceleratorTable());
    CRSettingsMenu *menu=new CRSettingsMenu(&wm,props,9000,LVFontRef(),acc,rc,lString32("This book"));
    wm.activateWindow(menu);
    return menu;
}
static CRMenu *child(CRMenu *parent,int index) {
    return static_cast<CRMenu *>(parent->getItems()[index]);
}
static int check(const char *skin,const char *out) {
    TouchScreen screen; Manager wm(&screen);
    CHECK(wm.loadSkin(lString32(skin)));
    CRPropRef original=LVCreatePropsContainer();
    original->setString(PROP_FONT_FACE,"DejaVu Sans");
    original->setInt(PROP_FONT_SIZE,42);
    original->setString(PROP_FONT_WEIGHT_EMBOLDEN,"0");
    original->setInt(PROP_EMBEDDED_FONTS,1);
    original->setInt(PROP_INTERLINE_SPACE,100);
    original->setString(pbuilanguage::property, pbuilanguage::system);
    CRPropRef staged=LVClonePropsContainer(original);
    CRSettingsMenu *root=makeMenu(wm,staged);
    CHECK(root->isSettingsEditor() && !root->isActionMenu() && root->getItems().length()==9);
    CHECK(root->getItems()[0]->getLabel()=="Font & text");
    CHECK(root->getItems()[4]->getLabel()=="Interface language");
    CHECK(root->getItems()[6]->getLabel()=="Default reader");
    CHECK(root->getItems()[7]->getLabel()=="Dictionaries");
    CHECK(root->getItems()[8]->getLabel()=="About & updates");
    CHECK(child(root,8)->getItems().length()==3);
    CHECK(!root->settingsChanged());
    CHECK(!staged->getBoolDef(PROP_POCKETBOOK_DICT_TOOLBAR, true));
    CRMenu *controls = child(root,3);
    CRMenu *dictionaryToolbar = nullptr;
    for (int i=0;i<controls->getItems().length();++i) {
        if (controls->getItems()[i]->getLabel()=="Dictionary toolbar")
            dictionaryToolbar = static_cast<CRMenu *>(controls->getItems()[i]);
    }
    CHECK(dictionaryToolbar && dictionaryToolbar->getItems().length()==2);
    for (int rotated=0;rotated<2;++rotated) {
        wm.reconfigure(rotated?1448:1072,rotated?1072:1448,rotated?CR_ROTATE_ANGLE_90:CR_ROTATE_ANGLE_0);
        root->reconfigure(CRGUI_CONFIGURE_FLAG_SCREEN_ORIENTATION);
        wm.update(true,true);
        CHECK(root->getPageCount()<=2);
        lvRect header,client,footer;
        CHECK(root->getTitleRect(header) && root->getClientRect(client) && root->getScrollRect(footer));
        CHECK(header.bottom==client.top && client.bottom==footer.top);
        preview(screen,std::string(out)+(rotated?"/grouped-landscape.pgm":"/grouped-portrait.pgm"));
        CRMenu *defaults = child(root, 6);
        CHECK(defaults->onSelect() == 1 && wm.getTopVisibleWindow() == defaults);
        wm.update(true, true);
        CHECK(defaults->getItems().length() == 7);
        CHECK(defaults->getItems()[0]->getLabel() == "All supported formats");
        CHECK(defaults->getItems()[1]->getLabel() == "FictionBook");
        CHECK(defaults->getItems()[2]->getLabel() == "EPUB");
        using Check = CRMenuItem::CheckState;
        auto checkState = [&](int item) { return defaults->getItems()[item]->getCheckState(); };
        CHECK(checkState(0) == Check::Unchecked && checkState(1) == Check::Unchecked);
        lvRect formats;
        CHECK(defaults->getClientRect(formats));
        int epubY = formats.top + 2 * defaults->getItemHeight() + defaults->getItemHeight() / 2;
        defaults->onTouchEvent(formats.left + 70, epubY, CRTOUCH_DOWN);
        defaults->onTouchEvent(formats.left + 70, epubY, CRTOUCH_UP);
        wm.processPostedEvents();
        CHECK(defaults->onCommand(MCMD_SELECT_2));
        CHECK(wm.getTopVisibleWindow() == defaults);
        CHECK(checkState(0) == Check::Mixed && checkState(1) == Check::Checked &&
              checkState(2) == Check::Checked && checkState(3) == Check::Unchecked);
        wm.update(true, true);
        preview(screen, std::string(out) + (rotated ? "/default-reader-landscape.pgm" : "/default-reader-portrait.pgm"));
        CHECK(defaults->onCommand(MCMD_SELECT_1));
        for (int item = 0; item < defaults->getItems().length(); ++item)
            CHECK(checkState(item) == Check::Checked);
        CHECK(defaults->onCommand(MCMD_SELECT_3));
        CHECK(checkState(0) == Check::Mixed && checkState(2) == Check::Unchecked);
        CHECK(defaults->onCommand(MCMD_SELECT_1));
        CHECK(checkState(0) == Check::Checked && checkState(2) == Check::Checked);
        CHECK(defaults->onCommand(MCMD_SELECT_1));
        for (int item = 0; item < defaults->getItems().length(); ++item)
            CHECK(checkState(item) == Check::Unchecked);
        CHECK(defaults->onCommand(MCMD_SELECT_2));
        CHECK(defaults->onCommand(DCMD_BUTTON_PRESSED, BTN_CLOSE));
        CHECK(wm.getTopVisibleWindow() == root && !root->settingsChanged() && wm.applied == 0);
        CHECK(defaults->onSelect() == 1 && checkState(1) == Check::Unchecked);
        CHECK(defaults->onCommand(DCMD_BUTTON_PRESSED, BTN_SETTINGS_DONE));
        CHECK(wm.getTopVisibleWindow() == root && wm.applied == 0);
        CRMenu *fonts=child(root,0);
        CHECK(fonts->getItems().length()==6);
        wm.activateWindow(fonts); wm.update(true,true);
        CHECK(fonts->getPageCount()==1);
        CHECK(fonts->getRect().width()==screen.getWidth() && fonts->getRect().height()==screen.getHeight());
        preview(screen,std::string(out)+(rotated?"/font-landscape.pgm":"/font-portrait.pgm"));
        // Exercise real button hit targets through the event queue.
        lvRect rows; CHECK(fonts->getClientRect(rows));
        int rowHeight=fonts->getItemHeight();
        int x=rows.right-50, y=rows.top+rowHeight+rowHeight*3/4;
        fonts->onTouchEvent(x,y,CRTOUCH_DOWN);
        fonts->onTouchEvent(x,y,CRTOUCH_UP);
        wm.processPostedEvents();
        CHECK(staged->getIntDef(PROP_FONT_SIZE)==43);
        fonts->onCommand(DCMD_SETTINGS_STEP,2);
        wm.update(false,true);
        // Direct controls change the staged copy, and their bounds are rebuilt.
        CHECK(fonts->onCommand(DCMD_SETTINGS_STEP,1*2+1));
        CHECK(staged->getIntDef(PROP_FONT_SIZE)==43);
        wm.update(false,false);
        CHECK(fonts->onCommand(DCMD_SETTINGS_STEP,1*2));
        CHECK(staged->getIntDef(PROP_FONT_SIZE)==42);
        CHECK(fonts->onCommand(DCMD_SETTINGS_CHOICE,3*2+1));
        CHECK(staged->getIntDef(PROP_EMBEDDED_FONTS)==0);
        CHECK(original->getIntDef(PROP_EMBEDDED_FONTS)==1);
        CHECK(root->settingsChanged());
        fonts->onCommand(DCMD_SETTINGS_CHOICE,3*2);
        CHECK(!root->settingsChanged());
        staged->setInt(PROP_FONT_SIZE,200);
        fonts->onCommand(DCMD_SETTINGS_STEP,2);
        CHECK(staged->getIntDef(PROP_FONT_SIZE)==195);
        staged->setInt(PROP_FONT_SIZE,16);
        fonts->onCommand(DCMD_SETTINGS_STEP,2);
        CHECK(staged->getIntDef(PROP_FONT_SIZE)==16);
        staged->setInt(PROP_FONT_SIZE,300);
        fonts->onCommand(DCMD_SETTINGS_STEP,3);
        CHECK(staged->getIntDef(PROP_FONT_SIZE)==300);
        staged->setInt(PROP_FONT_SIZE,42);
        fonts->requestFullRedraw(); wm.update(false,true);
        std::vector<lUInt32> sample;
        LVRef<LVDrawBuf> canvas=screen.getCanvas();
        int sampleTop=rows.top+(rowHeight+1)*5;
        for(int y=sampleTop;y<rows.bottom;++y)
            for(int x=rows.left;x<rows.right;++x) sample.push_back(canvas->GetPixel(x,y));
        int baseWeight=LVRendGetBaseFontWeight();
        // Font weight is an explicit picker even with a short choice list.
        CHECK(fonts->onCommand(MCMD_SELECT_3));
        CHECK(wm.getTopVisibleWindow()==child(fonts,2));
        CRMenu *weight=child(fonts,2);
        CHECK(weight->onCommand(MCMD_SELECT_6));
        CHECK(staged->getStringDef(PROP_FONT_WEIGHT_EMBOLDEN)=="1.25");
        CHECK(wm.getTopVisibleWindow()==fonts);
        CHECK(fonts->getItems()[5]->isSettingsPreview());
        wm.update(false,true);
        size_t pixel=0; bool different=false;
        for(int y=sampleTop;y<rows.bottom;++y)
            for(int x=rows.left;x<rows.right;++x)
                if(canvas->GetPixel(x,y)!=sample[pixel++]) different=true;
        CHECK(different && LVRendGetBaseFontWeight()==baseWeight);
        staged->setString(PROP_FONT_WEIGHT_EMBOLDEN,"0");
        // Back returns to the group list without applying anything.
        CHECK(fonts->onCommand(DCMD_BUTTON_PRESSED,BTN_CLOSE));
        CHECK(wm.getTopVisibleWindow()==root && wm.applied==0);
    }
    CRMenu *language = child(root, 4);
    CHECK(language->getItems().length() == 21);
    CHECK(language->getSubmenuValue() == "Device language");
    CHECK(language->getItems()[4]->getLabel() == "Deutsch");
    CHECK(root->onCommand(MCMD_SELECT_5, 0) && wm.getTopVisibleWindow() == language);
    CHECK(language->onCommand(MCMD_SELECT_5));
    CHECK(wm.getTopVisibleWindow() == root && root->settingsChanged());
    CHECK(language->getSubmenuValue() == "Deutsch");
    CHECK(staged->getStringDef(pbuilanguage::property) == "de");
    CHECK(original->getStringDef(pbuilanguage::property) == pbuilanguage::system && wm.applied == 0);
    wm.update(true,true);
    lvRect header; CHECK(root->getTitleRect(header));
    root->onTouchEvent(header.left+50,header.top+header.height()/2,CRTOUCH_DOWN);
    root->onTouchEvent(header.left+50,header.top+header.height()/2,CRTOUCH_UP);
    wm.processPostedEvents();
    CHECK(wm.applied==0 && wm.getWindowCount()==0);
    staged=LVClonePropsContainer(original);
    root=makeMenu(wm,staged);
    language=child(root,4);
    CHECK(language->getSubmenuValue() == "Device language");
    CHECK(root->onCommand(MCMD_SELECT_5, 0) && wm.getTopVisibleWindow() == language);
    CHECK(language->onCommand(MCMD_SELECT_5));
    CRMenu *fonts=child(root,0);wm.activateWindow(fonts);
    fonts->onCommand(DCMD_SETTINGS_STEP,3);
    wm.update(true,true); CHECK(fonts->getTitleRect(header));
    fonts->onTouchEvent(header.right-50,header.top+header.height()/2,CRTOUCH_DOWN);
    fonts->onTouchEvent(header.right-50,header.top+header.height()/2,CRTOUCH_UP);
    wm.processPostedEvents();
    CHECK(wm.applied==1 && wm.getWindowCount()==0);
    CHECK(staged->getStringDef(pbuilanguage::property) == "de");
    // Long-press MAIN_MENU uses the same layout, with immediate commands and
    // no staged settings, while retaining configured tools and parameters.
    CRGUIAcceleratorTableRef shortcuts(new CRGUIAcceleratorTable());
    CRGUIAcceleratorTableRef configured(new CRGUIAcceleratorTable());
    const int legacy[]={PB_CMD_MAIN_MENU,MCMD_ABOUT,MCMD_RECENT_BOOK_LIST,MCMD_CITES_LIST,MCMD_CITE,
        DCMD_SAVE_HISTORY,DCMD_SAVE_TO_CACHE,MCMD_HELP,MCMD_HELP_KEYS};
    for (int i=0;i<9;++i) configured->add(i+1,0,legacy[i],0);
    configured->add(10,0,MCMD_BOOKMARK_LIST,0);
    configured->add(11,0,DCMD_PAGEDOWN,10);
    for (int rotated=0;rotated<2;++rotated) {
        wm.reconfigure(rotated?1448:1072,rotated?1072:1448,rotated?CR_ROTATE_ANGLE_90:CR_ROTATE_ANGLE_0);
        CRMenu *reader=createReaderMenu(&wm,shortcuts,configured,true);
        wm.activateWindow(reader); wm.update(true,true);
        CHECK(reader->isActionMenu() && !reader->settingsChanged());
        CHECK(reader->getItems().length()==6 && reader->getPageCount()==1);
        CHECK(reader->getItems()[0]->getId()==MCMD_SETTINGS && reader->getItems()[0]->getLabel()=="Settings");
        CHECK(reader->getItems()[2]->getId()==MCMD_BOOKMARK_LIST_GO_MODE);
        CHECK(configured->length()==11);
        preview(screen,std::string(out)+(rotated?"/reader-menu-landscape.pgm":"/reader-menu-portrait.pgm"));
        lvRect rows; CHECK(reader->getClientRect(rows));
        reader->onTouchEvent(rows.left+70,rows.top+reader->getItemHeight()/2,CRTOUCH_DOWN);
        reader->onTouchEvent(rows.left+70,rows.top+reader->getItemHeight()/2,CRTOUCH_UP);
        wm.processPostedEvents();
        CHECK(wm.lastCommand==MCMD_SETTINGS && wm.lastParam==0 && wm.applied==1 && wm.getWindowCount()==0);
        CHECK(original->getIntDef(PROP_FONT_SIZE)==42);
        reader=createReaderMenu(&wm,shortcuts,configured,true);
        wm.activateWindow(reader); wm.update(true,true);
        CHECK(reader->onCommand(MCMD_SELECT_6));
        CRMenu *more=static_cast<CRMenu *>(wm.getTopVisibleWindow());
        CHECK(more!=reader && more->getLabel()=="More tools" && more->isActionMenu());
        CHECK(more->findItem(DCMD_SAVE_HISTORY) && more->findItem(DCMD_SAVE_TO_CACHE) && more->findItem(MCMD_HELP_KEYS));
        CHECK(more->findItem(MCMD_RECENT_BOOK_LIST));
        CHECK(more->findItem(MCMD_BOOKMARK_LIST)->getLabel()=="Save a bookmark");
        wm.update(true,true);
        preview(screen,std::string(out)+(rotated?"/reader-tools-landscape.pgm":"/reader-tools-portrait.pgm"));
        CRMenuItem *custom=more->findItem(DCMD_PAGEDOWN); CHECK(custom);
        CHECK(custom->onSelect()==1);
        CHECK(wm.lastCommand==DCMD_PAGEDOWN && wm.lastParam==10 && wm.getWindowCount()==0);
        wm.processPostedEvents();
        reader=createReaderMenu(&wm,shortcuts,configured,false);
        wm.activateWindow(reader); wm.update(true,true);
        CHECK(reader->getTitleRect(header)); int last=wm.lastCommand;
        reader->onTouchEvent(header.right-50,header.top+header.height()/2,CRTOUCH_DOWN);
        reader->onTouchEvent(header.right-50,header.top+header.height()/2,CRTOUCH_UP);
        wm.processPostedEvents();
        CHECK(wm.getWindowCount()==0 && wm.lastCommand==last && wm.applied==1);
    }
    puts("PASS: actual grouped settings, portrait/landscape, staged values, pickers, Back, Cancel and Done; long-press reader menu, Settings touch route, retained tools, custom parameters and Read");
    return 0;
}
// Test the shipped ru.mo with the same menu path used on PB634.
static int checkRussianSettings(const char *skin,const char *ruMo) {
    CRMoFileTranslator *translator = new CRMoFileTranslator();
    CHECK(translator->openMoFile(Utf8ToUnicode(ruMo)));
    CRI18NTranslator::setTranslator(translator);
    crCurrentLang=U"ru";
    CHECK(lString32(_("Settings")) == Utf8ToUnicode("Настройки"));
    CHECK(CRI18NTranslator::translate(NULL)[0] == '\0');
    // Untranslated labels must never read past the end of a sorted .mo catalog.
    CHECK(lString8(CRI18NTranslator::translate("zzzzzz-untranslated-menu-label")) == "zzzzzz-untranslated-menu-label");
    CHECK(lString8(CRI18NTranslator::translate("")).empty());
    {
    TouchScreen screen;
    Manager wm(&screen);
    CHECK(wm.loadSkin(lString32(skin)));
    CRPropRef props=LVCreatePropsContainer();
    props->setString(PROP_FONT_FACE,"DejaVu Sans");
    props->setInt(PROP_FONT_SIZE,42);
    CRSettingsMenu *settings=makeMenu(wm,props);
    CHECK(settings->getLabel()==Utf8ToUnicode("Настройки"));
    CHECK(settings->getItems().length()==9);
    CHECK(settings->getItems()[6]->getLabel()==Utf8ToUnicode("Читалка по умолчанию"));
    wm.update(true,true);
    CRMenu *fontMenu=child(settings,0);
    wm.activateWindow(fontMenu);
    wm.update(true,true);
    CHECK(fontMenu->onCommand(DCMD_BUTTON_PRESSED, BTN_CLOSE));
    CHECK(wm.getTopVisibleWindow()==settings);
    CRMenu *advancedMenu=child(settings,5);
    CHECK(advancedMenu->getLabel()==Utf8ToUnicode("Дополнительно"));
    wm.activateWindow(advancedMenu);
    wm.update(true,true);
    CHECK(advancedMenu->onCommand(DCMD_BUTTON_PRESSED, BTN_CLOSE));
    CHECK(wm.getTopVisibleWindow()==settings);
    wm.reconfigure(1448,1072,CR_ROTATE_ANGLE_90);
    settings->reconfigure(CRGUI_CONFIGURE_FLAG_SCREEN_ORIENTATION);
    wm.update(true,true);
    CHECK(settings->onCommand(DCMD_BUTTON_PRESSED, BTN_CLOSE));
    wm.processPostedEvents();
    CHECK(wm.getWindowCount()==0);
    }
    CRI18NTranslator::setTranslator(NULL);
    puts("PASS: Russian ru.mo loads; localized Settings renders groups and rotates");
    crCurrentLang=U"en";
    return 0;
}
int main(int argc,char **argv) {
    CHECK(argc==6);
    InitFontManager(lString8()); crCurrentLang=lString32("en");
    CHECK(fontMan->RegisterFont(lString8(argv[1])));
    CHECK(fontMan->RegisterFont(lString8(argv[2])));
    int result=check(argv[3],argv[4]);
    if (result==0) result=checkRussianSettings(argv[3],argv[5]);
    ShutdownFontManager(); return result;
}
