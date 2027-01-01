// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      menu.c
//      Purpose :   The menu : resetting, programs, cards, cartridges, and the settings.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Print Screen opens it, over the machine's display, and the machine stops (and is silent) while it is open.
//
//          Up, down                        Move
//          Return                          Do what is chosen, or change it
//          Left, right                     Change it
//          Print Screen or Escape          Close it
//
//      The keyboard's handler only puts keys in a queue. They are used by the task that runs the machine, so
//      nothing changes in the middle of a frame. (From the BBC emulator's menu.c.)
//

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "menu.h"
#include "input.h"
#include "sam_module.h"
#include "display_module.h"
#include "sound_module.h"
#include "storage_module.h"
#include "usb_keycodes.h"

#define COLUMNS         (40)                                                        // Characters across
#define ROWS            (28)                                                        // and down
#define FIRST_ROW       (2)                                                         // Of the items
#define VALUE_COLUMN    (24)                                                        // Where their values are
#define LIST_ROWS       (ROWS - FIRST_ROW - 3)                                      // Of the list of files
#define MAX_ENTRIES     (512)
#define SCALE           (3)                                                         // Pixel size
#define CELL_WIDTH      (6 * SCALE)                                                 // A character's size
#define CELL_HEIGHT     (8 * SCALE)
#define BOX_WIDTH       ((COLUMNS + 2) * CELL_WIDTH)                                // With a character's border
#define BOX_HEIGHT      ((ROWS + 2) * CELL_HEIGHT)
#define BOX_X           ((DSP_WIDTH - BOX_WIDTH) / 2)
#define BOX_Y           ((DSP_HEIGHT - BOX_HEIGHT) / 2)
#define KEYS            (16)                                                        // In the queue, a power of 2

#define COLOUR_BORDER   (0x404040)
#define COLOUR_PAPER    (0x101018)
#define COLOUR_INK      (0xFFFFFF)
#define COLOUR_TITLE    (0xFFD800)
#define COLOUR_OTHER    (0x808080)

typedef struct {
    const char *name;                                                               // NULL for a gap
    void (*value)(char *buffer,int size);                                           // What it is now, or NULL
    void (*change)(int direction);                                                  // Left (-1) or right (1), or NULL
    void (*choose)(void);                                                           // Return, or NULL : the same as right
} ITEM;

typedef struct {
    char name[FS_MAXFILENAMESIZE+1];
    bool isDirectory;
    bool isOther;                                                                   // Not one that this can use
} ENTRY;


static bool open = false;
static bool changed = false;                                                        // It needs drawing.
static bool settingsChanged = false;                                                // They need saving.
static bool wasPaused = false;                                                      // Before it was opened
static int selected = 0;
static uint8_t keyQueue[KEYS];                                                      // From the keyboard's handler
static uint32_t keysIn = 0,keysOut = 0;
static bool browsing = false;                                                       // Choosing a file
static int browsingFor = 0;                                                         // This drive
static ENTRY *entries = NULL;                                                       // What is in the directory
static int entryCount,entry,top;                                                    // How many, the one chosen, the first shown
static char directory[FS_MAXFILENAMESIZE+1] = "";                                   // Where it is looking
static char message[COLUMNS*2+1] = "";                                              // Said until the next key
static char text[ROWS][COLUMNS+1];                                                  // What is shown
static char shown[ROWS][COLUMNS];                                                   // What is on the display already
static uint8_t shownLit[ROWS];                                                         // and the row that is chosen
static bool drawBox = true;                                                         // None of it is

/**
 * @brief      A list that would start at the top of the storage starts in the computer's own directory, if there is one.
 */
static void _StartAtHome(void) {
    FSOBJECTINFO info;
    if (strcmp(directory,"/") == 0 && FSStatus("/software/sam-coupe",&info) >= 0 && info.isDirectory) strcpy(directory,"/software/sam-coupe");
}

static void _Open(void);
static void _Close(void);

// *******************************************************************************************
//
//                                      What it can do
//
// *******************************************************************************************

static void _Say(const char *format,...) {
    va_list args;
    va_start(args,format);
    vsnprintf(message,sizeof(message),format,args);
    va_end(args);
}

static void _Reset(void) { _Close();INPRestart(); }
static void _PressReset(void) { _Close();SAMPressReset(); }
static void _PressBreak(void) { _Close();SAMPressBreak(); }

static const char *_Last(const char *name) {                                        // Without its directory
    const char *slash = strrchr(name,'/');
    return (slash == NULL || slash[1] == '\0') ? name : slash + 1;
}

static void _File(const char *where,char *buffer,int size) { snprintf(buffer,size,"%s",where[0] ? _Last(where) : "Empty"); }
static void _Disk0(char *buffer,int size) { _File(DSKWhere(0),buffer,size); }
static void _Disk1(char *buffer,int size) { _File(DSKWhere(1),buffer,size); }
static void _StartDisk(void) {
    if (DSKWhere(0)[0] == '\0') { _Say("There is no disk in drive 1");return; }
    _Close();INPStartDisk();
}

static void _Speed(char *buffer,int size) {
    const int speed = SAMGetSpeed();
    if (speed > 1) snprintf(buffer,size,"%d times",speed);                          // (-speed or control.py)
    else snprintf(buffer,size,"%s",(speed == 0) ? "Flat out" : "Normal");
}
static void _ChangeSpeed(int direction) { SAMSetSpeed(SAMGetSpeed() == 1 ? 0 : 1); }

static void _Volume(char *buffer,int size) { snprintf(buffer,size,"%d%%",SETGetVolume()); }
static void _ChangeVolume(int direction) { SETSetVolume((SETGetVolume() / 10 * 10 + direction * 10 + 110) % 110); }

static void _Turbo(char *buffer,int size) { snprintf(buffer,size,"%s",SAMGetTurbo() ? "Turbo" : "Real"); }
static void _ChangeTurbo(int direction) { SAMSetTurbo(!SAMGetTurbo()); }

static void _Mouse(char *buffer,int size) { snprintf(buffer,size,"%s",KEYGetMouse() ? "In" : "Out"); }
static void _ChangeMouse(int direction) { KEYSetMouse(!KEYGetMouse()); }
static void _Memory(char *buffer,int size) { snprintf(buffer,size,"%dK",SAMGetMemory()); }
static void _ChangeMemory(int direction) { SAMSetMemory((SAMGetMemory() == 256) ? 512 : 256);_Say("Restart it now"); }

static void _Browse(int what);
static void _Browse0(void) { _Browse(0); }
static void _Browse1(void) { _Browse(1); }
static void _ROM(char *buffer,int size) { snprintf(buffer,size,"%s",SAMROMName(SAMGetROM())); }

/**
 * @brief      Go on to the next ROM that there is.
 */
static void _ChangeROM(int direction) {
    const int was = SAMGetROM();
    int rom = was;
    do rom = (rom + direction + SAM_ROMS) % SAM_ROMS; while (rom != was && !SAMHasROM(rom));
    SAMSetROM(rom);
    _Say(rom == was ? "There is no other ROM" : "Restart it now");
}

static const ITEM items[] = {
    { "Restart",NULL,NULL,_Reset },
    { "Memory",_Memory,_ChangeMemory,NULL },
    { "ROM",_ROM,_ChangeROM,NULL },
    { "RESET button",NULL,NULL,_PressReset },
    { "BREAK button",NULL,NULL,_PressBreak },
    { NULL,NULL,NULL,NULL },
    { "Drive 1",_Disk0,NULL,_Browse0 },
    { "Drive 2",_Disk1,NULL,_Browse1 },
    { "Restart, and start drive 1",NULL,NULL,_StartDisk },
    { NULL,NULL,NULL,NULL },
    { "Z80",_Turbo,_ChangeTurbo,NULL },
    { "Speed",_Speed,_ChangeSpeed,NULL },
    { "Mouse",_Mouse,_ChangeMouse,NULL },
    { "Volume",_Volume,_ChangeVolume,NULL },
    { NULL,NULL,NULL,NULL },
    { "Close",NULL,NULL,_Close }
};

#define ITEMS           ((int)(sizeof(items) / sizeof(ITEM)))

// *******************************************************************************************
//
//                                       Choosing a file
//
// *******************************************************************************************

//
//      It lists the directories, the files that suit, and "(none)". The machine isn't reset.
//
#define NOTHING_IN      "(none)"
#define NEW_ONE         "(make an empty one here)"

static int _Compare(const void *a,const void *b) {
    const ENTRY *ea = a,*eb = b;
    if (ea->isDirectory != eb->isDirectory) return ea->isDirectory ? -1 : 1;
    if (ea->isOther != eb->isOther) return ea->isOther ? 1 : -1;
    return strcasecmp(ea->name,eb->name);
}

static bool _IsWanted(const char *name) {
    static const char *disks[] = { ".dsk",".mgt",".sad",".img",".edsk",".sdf",NULL };
    const char *type = strrchr(name,'.');
    for (const char **t = disks;type != NULL && *t != NULL;t++) if (strcasecmp(type,*t) == 0) return true;
    return false;
}

static void _AddEntry(const char *name,bool isDirectory) {
    strcpy(entries[entryCount].name,name);
    entries[entryCount].isOther = false;entries[entryCount++].isDirectory = isDirectory;
}

/**
 * @brief      Add what is in the directory. All of it is shown, so that one with nothing for this in it doesn't look
 *             empty. What can't be used is grey, after the rest, and doesn't take the last quarter of the room.
 */
static void _AddFound(const char *name,bool isDirectory,bool isWanted) {
    if (!isDirectory && !isWanted && entryCount >= MAX_ENTRIES * 3 / 4) return;
    _AddEntry(name,isDirectory);
    entries[entryCount - 1].isOther = !isDirectory && !isWanted;
}

static void _ReadDirectory(void) {
    entryCount = entry = top = 0;
    _AddEntry(NOTHING_IN,false);
    _AddEntry(NEW_ONE,false);
    if (strcmp(directory,"/") != 0) _AddEntry("..",true);
    int first = entryCount;
    int32_t h = FSOpenDirectory(directory);
    if (h < 0) return;
    FSOBJECTINFO info;
    int32_t e;
    while (entryCount < MAX_ENTRIES && ((e = FSReadDirectory(h,&info)) == 0 || e == FSERR_BADNAME)) {
        if (e != 0 || info.name[0] == '.' || info.isHidden) continue;
        _AddFound(info.name,info.isDirectory,_IsWanted(info.name));
    }
    FSCloseDirectory(h);
    qsort(entries + first,entryCount - first,sizeof(ENTRY),_Compare);
}

static void _Browse(int what) {
    if (!STGIsAvailable()) { _Say("There is no storage");return; }
    if (entries == NULL) entries = malloc(sizeof(ENTRY) * MAX_ENTRIES);
    if (entries == NULL) { _Say("There is no memory for it");return; }
    const char *last = DSKWhere(what);
    if (last[0] == '\0') last = DSKWhere(1 - what);
    snprintf(directory,sizeof(directory),"%s",(last[0] == '/') ? last : "/");       // It starts where the last one is.
    char *slash = strrchr(directory,'/');
    slash[(slash == directory) ? 1 : 0] = '\0';
    _StartAtHome();
    browsing = true;browsingFor = what;
    _ReadDirectory();
}

/**
 * @brief      Make an empty disk in this directory. Its name is new, or new2 and so on if that is there.
 */
static bool _Create(char *name) {
    FSOBJECTINFO info;
    for (int n = 1;n < 100;n++) {
        char number[4] = "";
        if (n > 1) snprintf(number,sizeof(number),"%d",n);
        const int length = snprintf(name,FS_MAXFILENAMESIZE+1,"%s/new%s%s",directory[1] ? directory : "",number,".mgt");
        if (length > FS_MAXFILENAMESIZE) return false;
        if (FSStatus(name,&info) == 0) continue;
        return DSKCreate(name);
    }
    return false;
}

/**
 * @brief      Return, on the list.
 */
static void _ChooseEntry(void) {
    if (entryCount == 0) return;
    ENTRY *e = &entries[entry];
    if (e->isOther) { _Say("That file can't be used here");return; }
    char name[FS_MAXFILENAMESIZE+1];
    if (e->isDirectory && strcmp(e->name,"..") == 0) {                              // Up a directory
        char *slash = strrchr(directory,'/');
        slash[slash == directory ? 1 : 0] = '\0';
        _ReadDirectory();
        return;
    }
    if (strlen(directory) + strlen(e->name) + 1 > FS_MAXFILENAMESIZE) { _Say("The name is too long");return; }
    strcpy(name,directory);
    if (name[1] != '\0') strcat(name,"/");
    strcat(name,e->name);
    if (e->isDirectory) { strcpy(directory,name);_ReadDirectory();return; }         // Into one
    if (strcmp(e->name,NOTHING_IN) == 0) name[0] = '\0';
    if (strcmp(e->name,NEW_ONE) == 0 && !_Create(name)) { _Say("It can't be made");return; }
    if (!DSKInsert(browsingFor,name)) { _Say("It can't be used");return; }
    settingsChanged = true;browsing = false;
}

// *******************************************************************************************
//
//                                         Drawing
//
// *******************************************************************************************

static void _Print(int row,int column,const char *s) {
    for (;*s != '\0' && column < COLUMNS;column++,s++) if (column >= 0) text[row][column] = *s;
}

/**
 * @brief      Draw a character on the frame buffer.
 */
static void _DrawCharacter(uint8_t *fb,int column,int row,uint8_t c,uint32_t ink,uint32_t paper) {
    uint8_t *start = fb + (BOX_Y + (row + 1) * CELL_HEIGHT) * DSP_STRIDE + (BOX_X + (column + 1) * CELL_WIDTH) * DSP_BYTES_PER_PIXEL;
    const uint8_t *glyph = commonFont + ((c < 0x20 || c > 0x7E ? '?' : c) - 0x20) * 5;
    for (int line = 0;line < CELL_HEIGHT;line++) {
        uint8_t *p = start + line * DSP_STRIDE;
        for (int i = 0;i < CELL_WIDTH;i++) {
            const bool on = i / SCALE < 5 && (glyph[i / SCALE] & (1 << (line / SCALE)));
            const uint32_t colour = on ? ink : paper;
            *p++ = colour;*p++ = colour >> 8;*p++ = colour >> 16;
        }
    }
}

/**
 * @brief      Is a row of the list a file that can't be used ?
 */
static bool _IsOther(int row) {
    const int i = top + row - FIRST_ROW;
    return browsing && row >= FIRST_ROW && row < FIRST_ROW + LIST_ROWS && i < entryCount && entries[i].isOther;
}

/**
 * @brief      Work out what is shown, and draw it.
 */
static void _Draw(void) {
    static const char *titles[] = { "Drive 1","Drive 2" };
    const char *title = browsing ? titles[browsingFor] : "SAM Coupe";
    memset(text,' ',sizeof(text));
    for (int row = 0;row < ROWS;row++) text[row][COLUMNS] = '\0';
    _Print(0,(COLUMNS - (int)strlen(title)) / 2,title);
    if (browsing) {
        _Print(1,0,directory);
        if (entry < top) top = entry;
        if (entry >= top + LIST_ROWS) top = entry - LIST_ROWS + 1;
        for (int i = 0;i < LIST_ROWS && top + i < entryCount;i++) {
            _Print(FIRST_ROW + i,1,entries[top + i].name);
            int length = strlen(entries[top + i].name);
            if (entries[top + i].isDirectory) _Print(FIRST_ROW + i,length + 1,"/");
        }
        if (entryCount == 0) _Print(FIRST_ROW,1,"Nothing here");
    }
    for (int i = 0;i < ITEMS && !browsing;i++) {
        if (items[i].name == NULL) continue;
        _Print(FIRST_ROW + i,1,items[i].name);
        if (items[i].value != NULL) {
            char value[COLUMNS+1];
            items[i].value(value,sizeof(value));
            int column = COLUMNS - (int)strlen(value),first = strlen(items[i].name) + 2;
            if (column > VALUE_COLUMN) column = VALUE_COLUMN;                       // A long one starts further left
            _Print(FIRST_ROW + i,column < first ? first : column,value);
        }
    }
    int split = strlen(message);                                                    // A long one is on two rows.
    if (split > COLUMNS) for (split = COLUMNS;split > 1 && message[split] != ' ';split--) {}
    char half[COLUMNS*2+1];
    strcpy(half,message);half[split] = '\0';
    if (message[split] != '\0') _Print(ROWS - 2,(COLUMNS - (int)strlen(message + split + 1)) / 2,message + split + 1);
    if (split > 0) _Print((message[split] == '\0') ? ROWS - 2 : ROWS - 3,(COLUMNS - split) / 2,half);
    const char *prompt = browsing ? "RETURN chooses, ESC goes back" : "RETURN or arrows change, ESC closes";
    _Print(ROWS - 1,(COLUMNS - (int)strlen(prompt)) / 2,prompt);

    uint8_t *fb = DSPGetFrameBuffer();
    if (fb == NULL) return;
    if (drawBox) DSPFillRect(BOX_X,BOX_Y,BOX_WIDTH,BOX_HEIGHT,COLOUR_BORDER);
    for (int row = 0;row < ROWS;row++) {                                            // Only what has changed, or it flashes
        const bool lit = row == FIRST_ROW + (browsing ? entry - top : selected);
        const bool isOther = _IsOther(row);
        const uint8_t look = lit | (isOther << 1);
        if (!drawBox && look == shownLit[row] && memcmp(shown[row],text[row],COLUMNS) == 0) continue;
        memcpy(shown[row],text[row],COLUMNS);shownLit[row] = look;
        const uint32_t ink = isOther ? COLOUR_OTHER : lit ? COLOUR_PAPER : (row == 0) ? COLOUR_TITLE : COLOUR_INK,paper = lit ? COLOUR_INK : COLOUR_PAPER;
        for (int column = 0;column < COLUMNS;column++) _DrawCharacter(fb,column,row,text[row][column],ink,paper);
        if (!drawBox) DSPFlush(BOX_Y + (row + 1) * CELL_HEIGHT,CELL_HEIGHT);
    }
    if (drawBox) DSPFlush(BOX_Y,BOX_HEIGHT);
    drawBox = false;
}

// *******************************************************************************************
//
//                              Opening, closing, and its keys
//
// *******************************************************************************************

static void _Open(void) {
    if (open) return;
    open = changed = drawBox = true;browsing = false;selected = 0;message[0] = '\0';
    wasPaused = SAMIsPaused();
    SAMPause(true);SNDMute(true);
}

static void _Close(void) {
    if (!open) return;
    open = browsing = false;
    if (settingsChanged && !SETSave()) LOG("Can't save the settings");
    settingsChanged = false;
    SAMPause(wasPaused);SNDMute(wasPaused);
    if (DSPGetFrameBuffer() != NULL) {                                              // (The picture may not cover it.)
        DSPFillRect(BOX_X,BOX_Y,BOX_WIDTH,BOX_HEIGHT,0);
        DSPFlush(BOX_Y,BOX_HEIGHT);
    }
    SAMDrawNextFrame();                                                            // (All of it)
}

/**
 * @brief      A key, when the list of files is shown.
 */
static void _BrowseKey(uint8_t code) {
    switch (code) {
        case KEY_UP:        entry--;break;
        case KEY_DOWN:      entry++;break;
        case KEY_PAGEUP:    entry -= LIST_ROWS;break;
        case KEY_PAGEDOWN:  entry += LIST_ROWS;break;
        case KEY_ENTER: case KEY_KPENTER: _ChooseEntry();break;
        case KEY_ESC:       browsing = false;break;
        default:
            if (code >= KEY_A && code <= KEY_Z) for (int i = 1;i <= entryCount;i++) { // The first name with that letter, or the next
                const int e = (entry + i) % entryCount;
                if ((entries[e].name[0] | 0x20) == code - KEY_A + 'a') { entry = e;break; }
            }
    }
    if (entry >= entryCount) entry = entryCount - 1;
    if (entry < 0) entry = 0;
}

/**
 * @brief      A key, when the menu is.
 */
static void _MenuKey(uint8_t code) {
    const ITEM *item = &items[selected];
    int direction = (code == KEY_LEFT) ? -1 : 1;
    switch (code) {
        case KEY_UP: case KEY_DOWN:                                                 // Past any gap, and round
            direction = (code == KEY_UP) ? ITEMS - 1 : 1;
            do { selected = (selected + direction) % ITEMS; } while (items[selected].name == NULL);
            break;
        case KEY_ENTER: case KEY_KPENTER:
            if (item->choose != NULL) { item->choose();break; }
            // Fall through : the same as right
            __attribute__((fallthrough));
        case KEY_LEFT: case KEY_RIGHT:
            if (item->change != NULL) { item->change(direction);settingsChanged = true; }
            break;
        case KEY_ESC:
            _Close();break;
    }
}

/**
 * @brief      Use any keys pressed, and draw it if it has changed. Call it all the time.
 *
 * @return     true if it is open, so the machine is stopped.
 */
bool MENUpdate(void) {
    while (keysOut != __atomic_load_n(&keysIn,__ATOMIC_ACQUIRE)) {
        const uint8_t code = keyQueue[keysOut++ % KEYS];
        if (code == KEY_SYSRQ) { if (open) _Close(); else _Open(); }
        else if (open) {
            changed = true;message[0] = '\0';
            if (browsing) _BrowseKey(code); else _MenuKey(code);
        }
    }
    if (open && changed) { changed = false;_Draw(); }
    return open;
}

/**
 * @brief      A key has been pressed (in the keyboard's handler).
 *
 * @param[in]  code  Its USB code
 *
 * @return     true if it is for the menu, and the machine shouldn't have it.
 */
bool MENKey(uint8_t code) {
    if (!open && code != KEY_SYSRQ) return false;
    keyQueue[keysIn % KEYS] = code;
    __atomic_store_n(&keysIn,keysIn + 1,__ATOMIC_RELEASE);
    return true;
}
