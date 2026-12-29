// What we ask of Nickel, Kobo's own program. Its functions are looked up by name when it starts: one that a new version no
// longer has comes out null, and what needed it stays off instead of breaking the rest.
#pragma once
#include <QImage>
#include <QObject>
#include <QPixmap>
#include <QPoint>
#include <QSharedPointer>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVector>
#include <QWidget>
#include <cstring>
#include <QDateTime>
#include <functional>

namespace nickel {

// Room for an object of Nickel's that it builds and destroys itself. Its size here is only an upper bound.
template <int BYTES> struct Room { qint64 bytes[BYTES / 8]; void *at() { return bytes; } Room() { memset(bytes, 0, sizeof bytes); } };
typedef Room<16> Volume;     // 8 bytes: vtable and shared data
typedef Room<16> Mark;       // Bookmark, the same
typedef Room<80> Net;         // WirelessNetwork, exactly: Nickel keeps them in a row
typedef Room<128> Prefs;     // ReadingSettings, PowerSettings, ApplicationSettings…

#define NICKEL(X) \
    /* the window and what's on it */ \
    X(void *, controller, (), "_ZN20MainWindowController14sharedInstanceEv") \
    X(QWidget *, currentView, (const void *), "_ZNK20MainWindowController11currentViewEv") \
    X(void, popToFirstView, (void *), "_ZN20MainWindowController14popToFirstViewEv") \
    X(void, closeDialogs, (void *), "_ZN20MainWindowController18closeActiveDialogsEv") \
    X(void *, afterSetup, (), "_ZN24N3PostFTEWorkflowManager14sharedInstanceEv") \
    X(bool, setupDone, (void *), "_ZN24N3PostFTEWorkflowManager19isWorkflowCompletedEv") \
    /* a book */ \
    X(void, volumeById, (void *ret, const QString *id, const QString *db), "_ZN13VolumeManager7getByIdERK7QStringS2_") \
    X(bool, volumeValid, (const void *), "_ZNK6Volume7isValidEv") \
    X(void, volumeGone, (void *), "_ZN6VolumeD1Ev") \
    X(QObject *, volumes, (), "_ZN13VolumeManager14sharedInstanceEv") \
    X(QString, contentId, (const void *), "_ZNK7Content5getIdEv") \
    X(void, readAction, (void *self, QObject *parent, const void *volume), "_ZN19ReadBookActionProxyC1EP7QObjectRK6Volume") \
    X(void, readActionGo, (void *), "_ZN19ReadBookActionProxy10onSelectedEv") \
    X(void, finishBook, (QObject *volumes, void *volume, const void *device), "_ZN13VolumeManager14markAsFinishedER6VolumeRK6Device") \
    X(void, unreadBook, (QObject *volumes, void *volume, const void *device), "_ZN13VolumeManager12markAsUnreadER6VolumeRK6Device") \
    X(void, setBookState, (QObject *volumes, const QString &id, int state, const void *device), "_ZN13VolumeManager19updateReadingStatusERK7QString13ReadingStatusRK6Device") \
    X(void, closeBook, (), "_ZN17ReadingController16closeReadingViewEv") \
    /* the page */ \
    X(const void *, viewVolume, (const QWidget *), "_ZNK11ReadingView9getVolumeEv") \
    X(int, page, (QWidget *), "_ZN11ReadingView19fullBookCurrentPageEv") \
    X(int, pages, (QWidget *), "_ZN11ReadingView18fullBookTotalPagesEv") \
    X(int, chapterPage, (QWidget *), "_ZN11ReadingView18chapterCurrentPageEv") \
    X(int, chapterPages, (QWidget *), "_ZN11ReadingView17chapterTotalPagesEv") \
    X(QString, chapterTitle, (QWidget *), "_ZN11ReadingView15getChapterTitleEv") \
    X(void, goToPage, (QWidget *, int), "_ZN11ReadingView16goToFullBookPageEi") \
    X(int, pagesOf, (QWidget *, int words), "_ZN11ReadingView14pagesFromWordsEi") \
    X(void, goToChapterPage, (QWidget *, int from1), "_ZN11ReadingView8goToPageEi") \
    X(void, goToChapter, (QWidget *, int), "_ZN11ReadingView11goToChapterEi") \
    X(int, tocIndex, (QWidget *), "_ZN11ReadingView8tocIndexEv") \
    X(int, fileIndex, (QWidget *), "_ZN11ReadingView12chapterIndexEv") \
    X(void, here, (void *ret, QWidget *), "_ZN11ReadingView26bookmarkForCurrentLocationEv") \
    X(void, blinkNow, (QWidget *), "_ZN11ReadingView15forceFullUpdateEv") \
    X(void, blinkLater, (QWidget *), "_ZN11ReadingView19fullUpdateIncrementEv") \
    X(void, goToMark, (QWidget *, const void *mark), "_ZN11ReadingView12goToBookmarkERK8Bookmark") \
    X(void, showFound, (QWidget *, const void *mark), "_ZN11ReadingView21highlightSearchResultERK8Bookmark") \
    X(void, hideFound, (QObject *reader), "_ZN10WebkitView24unhighlightSearchResultsEv") \
    /* what is chosen on it */ \
    X(QString, chosenMark, (const QObject *menu), "_ZNK23SelectionMenuController15currentBookmarkEv") \
    X(void, markChosen, (QObject *, bool), "_ZN19SelectionController13saveHighlightEb") \
    X(void, choiceOver, (QObject *), "_ZN19SelectionController14clearSelectionEv") \
    X(void, redrawMark, (QObject *), "_ZN19SelectionController15refreshBookmarkEv") \
    X(void, unmarkChosen, (QObject *menu), "_ZN23SelectionMenuController15removeHighlightEv") \
    X(void, dictionaryNow, (QSharedPointer<QObject> *ret), "_ZN16DictionaryParser14sharedInstanceEv") \
    X(QString, define, (const QObject *dictionary, const QString &word, bool japanese), "_ZNK16DictionaryParser11htmlForWordERK7QStringb") \
    X(void, dictionaryOpen, (void *ret, const QObject *dictionary), "_ZNK16DictionaryParser16activeDictionaryEv") \
    X(void, dictionaryOf, (void *ret, const void *volume), "_ZN16DictionaryParser17defaultDictionaryERK6Volume") \
    X(bool, openDictionary, (QObject *dictionary, const void *which), "_ZN16DictionaryParser10initializeERK10Dictionary") \
    X(void, dictionaryGone, (void *), "_ZN10DictionaryD1Ev") \
    /* a picture on it */ \
    X(QPoint, fingerAt, (const void *gesture), "_ZNK10TapGesture8positionEv") \
    X(void, hit, (void *ret, const QObject *reader, const QPoint &at), "_ZNK10WebkitView13hitTestGlobalERK6QPoint") \
    X(void, hitGone, (void *), "_ZN17QWebHitTestResultD1Ev") \
    X(QPixmap, hitPicture, (const void *), "_ZNK17QWebHitTestResult6pixmapEv") \
    X(void, hitElement, (void *ret, const void *), "_ZNK17QWebHitTestResult7elementEv") \
    X(void, elementGone, (void *), "_ZN11QWebElementD1Ev") \
    X(void, elementParent, (void *ret, const void *), "_ZNK11QWebElement6parentEv") \
    X(void, elementFind, (void *ret, const void *, const QString &selector), "_ZNK11QWebElement9findFirstERK7QString") \
    X(QString, elementTag, (const void *), "_ZNK11QWebElement7tagNameEv") \
    X(QString, elementText, (const void *), "_ZNK11QWebElement11toPlainTextEv") \
    /* a place in a book */ \
    X(void, markNew, (void *), "_ZN8BookmarkC1Ev") \
    X(void, markGone, (void *), "_ZN8BookmarkD1Ev") \
    X(const QString &, markFile, (const void *), "_ZNK8Bookmark12getContentIdEv") \
    X(const QString &, markPath, (const void *), "_ZNK8Bookmark21getStartContainerPathEv") \
    X(int, markOffset, (const void *), "_ZNK8Bookmark14getStartOffsetEv") \
    X(void, nameMark, (void *, const QVariant &id), "_ZN8Bookmark5setIdERK8QVariant") \
    X(void, setMarkBook, (void *, const QVariant &), "_ZN8Bookmark11setVolumeIdERK8QVariant") \
    X(void, setMarkFile, (void *, const QVariant &), "_ZN8Bookmark12setContentIdERK8QVariant") \
    X(void, setMarkStart, (void *, const QVariant &), "_ZN8Bookmark21setStartContainerPathERK8QVariant") \
    X(void, setMarkStartChild, (void *, const QVariant &), "_ZN8Bookmark27setStartContainerChildIndexERK8QVariant") \
    X(void, setMarkStartAt, (void *, const QVariant &), "_ZN8Bookmark14setStartOffsetERK8QVariant") \
    X(void, setMarkEnd, (void *, const QVariant &), "_ZN8Bookmark19setEndContainerPathERK8QVariant") \
    X(void, setMarkEndChild, (void *, const QVariant &), "_ZN8Bookmark25setEndContainerChildIndexERK8QVariant") \
    X(void, setMarkOrigin, (void *, int), "_ZN8Bookmark9setOriginE14BookmarkOrigin") \
    X(void, setMarkEndAt, (void *, const QVariant &), "_ZN8Bookmark12setEndOffsetERK8QVariant") \
    /* his marks */ \
    X(bool, saveMark, (void *mark, const QString &db), "_ZN15BookmarkManager4saveER8BookmarkRK7QString") \
    X(void, deleteMark, (void *mark, const void *device), "_ZN15BookmarkManager10setDeletedER8BookmarkRK6Device") \
    X(void, markNamed, (void *ret, const QString &id, const QString &db, bool), "_ZN8Bookmark28retrieveBookmarkByBookmarkIdERK7QStringS2_b") \
    X(const QString &, markName, (const void *), "_ZNK8Bookmark5getIdEv") \
    X(void, setMarkText, (void *, const QVariant &), "_ZN8Bookmark7setTextERK8QVariant") \
    X(void, setMarkNote, (void *, const QVariant &), "_ZN8Bookmark13setAnnotationERK8QVariant") \
    X(void, setMarkKind, (void *, const QVariant &), "_ZN8Bookmark7setTypeERK8QVariant") \
    X(void, setMarkUser, (void *, const QVariant &), "_ZN8Bookmark9setUserIdERK8QVariant") \
    X(void, setMarkProgress, (void *, const QVariant &), "_ZN8Bookmark18setChapterProgressERK8QVariant") \
    X(void, setMarkMade, (void *, const QDateTime &), "_ZN8Bookmark14setDateCreatedERK9QDateTime") \
    X(void, setMarkChanged, (void *, const QDateTime &), "_ZN8Bookmark15setDateModifiedERK9QDateTime") \
    X(void, setMarkColor, (void *, int), "_ZN8Bookmark8setColorE14HighlightColor") \
    X(void, marksChanged, (QObject *reader, const void *volume), "_ZN19KepubBookReaderBase17annotationsSyncedERK6Volume") \
    /* settings */ \
    X(const void *, device, (), "_ZN6Device16getCurrentDeviceEv") \
    X(void, prefsNew, (void *self, const void *device, bool), "_ZN8SettingsC2ERK6Deviceb") \
    X(void, prefsGone, (void *self), "_ZN8SettingsD2Ev") \
    X(void *, powerPrefs, , "_ZTV13PowerSettings") \
    X(void *, readingPrefs, , "_ZTV15ReadingSettings") \
    X(void, saveLight, (void *prefs, int), "_ZN13PowerSettings18setFrontLightLevelEi") \
    X(int, savedLight, (void *prefs), "_ZN13PowerSettings18getFrontLightLevelEv") \
    X(void, saveWarmth, (void *prefs, int), "_ZN13PowerSettings15setColorSettingEi") \
    X(bool, autoWarm, (void *prefs), "_ZN13PowerSettings16autoColorEnabledEv") \
    X(void, setAutoWarm, (void *prefs, bool), "_ZN13PowerSettings19setAutoColorEnabledEb") \
    X(bool, dark, (void *prefs), "_ZN15ReadingSettings11getDarkModeEv") \
    X(void, setDark, (void *prefs, bool), "_ZN15ReadingSettings11setDarkModeEb") \
    X(QString, alignment, (void *prefs), "_ZN15ReadingSettings23getLastReadingAlignmentEv") \
    X(double, weight, (void *prefs, const QString &family), "_ZN15ReadingSettings20getReadingFontWeightERK7QString") \
    X(void, setWeight, (void *prefs, const QString &family, double), "_ZN15ReadingSettings20setReadingFontWeightERK7QStringd") \
    X(void *, appPrefs, , "_ZTV19ApplicationSettings") \
    X(QDateTime, lastSync, (void *prefs), "_ZN19ApplicationSettings15getLastSyncTimeEv") \
    X(void, darkChanged, (QWidget *), "_ZN11ReadingView15darkModeChangedEv") \
    /* networks, the sync and the power */ \
    X(QObject *, wireless, (), "_ZN15WirelessManager14sharedInstanceEv") \
    X(bool, wirelessUp, (const QObject *), "_ZNK15WirelessManager2upEv") \
    X(const QVector<Net> &, netsKnown, (const QObject *), "_ZNK15WirelessManager20knownNetworksInRangeEv") \
    X(const QVector<Net> &, netsOther, (const QObject *), "_ZNK15WirelessManager22unknownNetworksInRangeEv") \
    X(void, netNow, (void *ret, QObject *), "_ZN15WirelessManager14currentNetworkEv") \
    X(void, netSaved, (void *ret, QObject *, const QString &name), "_ZN15WirelessManager18knownNetworkBySSIDERK7QString") \
    X(void, netForget, (QObject *, const void *net), "_ZN15WirelessManager6forgetERK15WirelessNetwork") \
    X(void, netKeyed, (void *self, const void *net, const QString &psk, const QString &wep, const QString &user, const QString &key), "_ZN15WirelessNetworkC1ERKS_RK7QStringS4_S4_S4_") \
    X(void, netGone, (void *), "_ZN15WirelessNetworkD1Ev") \
    X(bool, netNull, (const void *), "_ZNK15WirelessNetwork6isNullEv") \
    X(QString, netName, (const void *), "_ZNK15WirelessNetwork4ssidEv") \
    X(double, netQuality, (const void *), "_ZNK15WirelessNetwork11linkQualityEv") \
    X(bool, netLocked, (const void *), "_ZNK15WirelessNetwork8isLockedEv") \
    X(bool, netWantsUser, (const void *), "_ZNK15WirelessNetwork5isEAPEv") \
    X(bool, netWep, (const void *), "_ZNK15WirelessNetwork5isWEPEv") \
    X(QObject *, internet, (), "_ZN23WirelessWorkflowManager14sharedInstanceEv") \
    X(bool, connected, (QObject *), "_ZN15WirelessManager9connectedEv") \
    X(bool, airplane, (QObject *), "_ZN23WirelessWorkflowManager14isAirplaneModeEv") \
    X(void, setAirplane, (QObject *, bool), "_ZN23WirelessWorkflowManager15setAirplaneModeEb") \
    X(void, connect, (QObject *), "_ZN23WirelessWorkflowManager23connectWirelessSilentlyEv") \
    X(bool, connecting, (const QObject *), "_ZNK23WirelessWorkflowManager12isConnectingEv") \
    X(void, scan, (QObject *, bool withItsDialog), "_ZN23WirelessWorkflowManager11performScanEb") \
    X(void, join, (QObject *, const void *net, bool), "_ZN23WirelessWorkflowManager11joinNetworkERK15WirelessNetworkb") \
    X(QObject *, syncer, (), "_ZN13N3SyncManager14sharedInstanceEv") \
    X(void, sync, (QObject *), "_ZN13N3SyncManager10silentSyncEv") \
    X(bool, syncing, (const QObject *), "_ZNK15SyncManagerBase9isSyncingEv") \
    X(QObject *, power, (), "_ZN22N3PowerWorkflowManager14sharedInstanceEv") \
    X(void, restart, (QObject *), "_ZN22N3PowerWorkflowManager6rebootEv") \
    X(void, wifiOver, (QObject *power), "_ZN22N3PowerWorkflowManager13attemptToKillEv") \
    X(QObject *, hardware, (), "_ZN15HardwareFactory14sharedInstanceEv") \
    X(int, timeToFull, (const QObject *hardware), "_ZNK3MTK22getTimeInSecondsToFullEv") \
    X(void, rowNew, (void *self, QWidget *parent), "_ZN14IconLeftButtonC1EP7QWidget") \
    X(QObject *, plug, (), "_ZN19PlugWorkflowManager14sharedInstanceEv") \
    X(void, connectToPc, (QObject *plug), "_ZN19PlugWorkflowManager18onCancelAndConnectEv") \
    X(QObject *, firstTime, (), "_ZN24N3PostFTEWorkflowManager14sharedInstanceEv") \
    X(bool, firstTimeOver, (QObject *), "_ZN24N3PostFTEWorkflowManager19isWorkflowCompletedEv") \
    X(QWidget *, yesOf, (const QObject *dialog), "_ZNK18ConfirmationDialog12acceptButtonEv") \
    X(QWidget *, noOf, (const QObject *dialog), "_ZNK18ConfirmationDialog12rejectButtonEv") \
    /* the light */ \
    X(void, lightNew, (void *self, QObject *parent), "_ZN10FrontLightC1EP7QObject") \
    X(int, light, (const void *), "_ZNK10FrontLight10brightnessEv") \
    X(int, minLight, (const void *), "_ZNK10FrontLight13minBrightnessEv") \
    X(int, maxLight, (const void *), "_ZNK10FrontLight13maxBrightnessEv") \
    X(void, setLight, (const void *, int, int ms), "_ZNK10FrontLight13setBrightnessEii") \
    X(int, warmth, (const void *), "_ZNK10FrontLight11temperatureEv") \
    X(int, minWarmth, (const void *), "_ZNK10FrontLight14minTemperatureEv") \
    X(int, maxWarmth, (const void *), "_ZNK10FrontLight14maxTemperatureEv") \
    X(void, setWarmth, (void *, int, bool, int ms), "_ZN10FrontLight14setTemperatureEibi") \
    X(void, warmByHour, (QObject *bedtime), "_ZN14BedtimeManager17adjustTemperatureEv") \
    /* the letters of the book: Kobo's own menu, never shown */ \
    X(void, fontMenuNew, (void *self, QWidget *view, QWidget *parent), "_ZN33ReadingMenuFontSettingsControllerC1EP11ReadingViewP7QWidget") \
    X(void, fontMenuLoad, (void *), "_ZN33ReadingMenuFontSettingsController8loadViewEv") \
    X(void, fontMenuRead, (void *), "_ZN33ReadingMenuFontSettingsController23updateFontSettingValuesEv") \
    X(void, fontMenuApply, (void *), "_ZN33ReadingMenuFontSettingsController17updateReadingViewEv") \
    X(void, setSize, (void *, int), "_ZN33ReadingMenuFontSettingsController14adjustFontSizeEi") \
    X(void, setFamily, (void *, const QString &), "_ZN33ReadingMenuFontSettingsController16adjustFontFamilyERK7QString") \
    X(void, setSpacing, (void *, int), "_ZN33ReadingMenuFontSettingsController17adjustLineSpacingEi") \
    X(void, setMargins, (void *, int), "_ZN33ReadingMenuFontSettingsController13adjustMarginsEi") \
    X(void, setJustified, (void *, QWidget *button), "_ZN33ReadingMenuFontSettingsController25justificationButtonTappedEP7QWidget") \
    X(QWidget *, sizeSlider, (const QWidget *), "_ZNK27ReadingMenuFontSettingsView16fontSizeScrubberEv") \
    X(QWidget *, spacingSlider, (const QWidget *), "_ZNK27ReadingMenuFontSettingsView19lineSpacingScrubberEv") \
    X(QWidget *, marginsSlider, (const QWidget *), "_ZNK27ReadingMenuFontSettingsView15marginsScrubberEv") \
    X(QWidget *, families, (const QWidget *), "_ZNK27ReadingMenuFontSettingsView16fontFaceDropDownEv") \
    X(QWidget *, justifyButton, (const QWidget *), "_ZNK27ReadingMenuFontSettingsView23fullJustificationButtonEv") \
    X(QWidget *, raggedButton, (const QWidget *), "_ZNK27ReadingMenuFontSettingsView23leftJustificationButtonEv") \
    X(void, fontList, (QStringList &), "_ZN14N3FontTypeUtil19commonDropdownSetupER11QStringList") \
    X(QVariant, familyNow, (const QWidget *), "_ZNK24MultiSelectTouchDropDown11currentDataEv") \
    X(bool, canWeigh, (const QString &family), "_ZN14N3FontTypeUtil14isMonotypeFontERK7QString")

#define NICKEL_FIELD(ret, name, args, symbol) ret (*name) args;     // no arguments at all, not even (): a piece of data
struct Functions { NICKEL(NICKEL_FIELD) };
#undef NICKEL_FIELD
extern Functions N;
bool lookUp();                                         // true when what everything else rests on is there

QWidget *window();                                     // Nickel's window, or null before it exists
QWidget *view();                                       // what Nickel shows now, under anything of ours
QWidget *reading();                                    // the book, when that is what it shows
QObject *reader();                                          // and what draws its pages
bool is(const QObject *o, const char *className);      // by its written class, with its parents

bool open(const QString &volumeId);                    // opens a book by Nickel's own way
void touch(const QPointF &from, const QPointF &to);      // a finger, for whatever is there now
QString openBook();                                    // the id of the one being read
void setState(const QString &volumeId, int state);     // 0 to read (from its beginning), 1 being read, 2 finished; Kobo tells the server
bool picture(const QPoint &at, QImage *image, QString *caption);    // the one under a finger on the page

QString define(const QString &word);                   // what the open dictionary writes about a word, exactly as it is written
// Opens the dictionary that Kobo would use for a book, and leaves open the one that was when it goes. `ok`: this Kobo has it.
class Dictionary {
public:
    explicit Dictionary(const QString &book);
    ~Dictionary();
    bool ok;
private:
    QSharedPointer<QObject> parser; Room<16> before; Q_DISABLE_COPY(Dictionary)
};

// Nickel's settings: `kind` is N.powerPrefs or N.readingPrefs. Null when this version of Nickel has none.
class Options {
public:
    explicit Options(void *kind);
    ~Options();
    void *at() { return ok ? prefs.at() : 0; }
private:
    Prefs prefs; bool ok;
};

// A place in a book by its sentences ("kobo.N.M" and a letter in it), from one to another.
class Place {
public:
    Place(const QString &book, const QString &file, int n, int m, int offset, int n2 = 0, int m2 = 0, int offset2 = 0);
    ~Place() { if (N.markGone) N.markGone(mark.at()); }
    const void *at() { return mark.at(); }
private:
    Mark mark; Q_DISABLE_COPY(Place)
};
// Where the open page begins. False if it can't be told.
bool here(QString *file, int *n, int *m, int *offset);

// The marks that Kobo keeps. One made on another device is kept as if it had been made here: its ends are pieces of the page and the letters in them.
struct Kept { QString id, book, file, user, text, note; QDateTime made; int n, m, at, n2, m2, at2; double progress; };
bool keepMark(const Kept &k);
bool dropMark(const QString &id);                      // false: there is none with that name
void redrawMarks();                                    // on the page that shows

// Kobo's program keeps the marks in a cloud of Kobo's too, by itself: it sends there those that never went, and takes off the Kobo
// every one of a book that isn't there when it asks for them. Those of the other devices stay out of both: they are Atril's.
void brought(const QVariantMap &names);                // which ones they are: the names of the marks, by their book's
void leaveOut(void *marks);                            // out of a list of Bookmarks
class WithBrought {                                    // that cloud's list of a book's marks and these with it, while it lives
public:
    WithBrought(const void *marks, const QString &book);
    ~WithBrought();
    const void *at() const { return &all; }
private:
    struct Slot { void *kind, *says; }; friend void leaveOut(void *);       // a Bookmark, as a list has it
    QVector<Slot> all, own; Q_DISABLE_COPY(WithBrought)
};

// Networks: what Kobo's own switch, list and sync button do, without its windows. How things go is told by the signals
// of N.wireless(), N.internet() and N.syncer().
struct Network { QString name; int bars; bool locked, wantsUser, known, now; };       // bars: 1 to 4; known: joined before
bool wifiOn();
void setWifi(bool on);
void findNetworks();
QVector<Network> networks();                           // what the last search found: the one in use, then by their strength
QString networkNow();
bool join(const QString &name, const QString &key = QString(), const QString &user = QString());        // a key takes the place of the one it had
int bars();                                            // of the network in use

// Calls `act` when `from` gives a signal, by its written form: "pageChanged(int)". False if it has no such signal.
typedef std::function<void(void **args)> Heard;                                        // args: 0 if the signal came from another thread
bool listen(QObject *from, const char *signal, const Heard &act);

void log(const char *format, ...) __attribute__((format(printf, 1, 2)));
void noteDeaths(const char *file);                    // crash.cc

}
