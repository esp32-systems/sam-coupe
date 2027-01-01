// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      filesupport.c
//      Purpose :   File I/O Support routines
//      Date :      4th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "runtime.h"
#include "sys/stat.h"
#include "errno.h"
#include "dirent.h"
#include <ctype.h>
#include <strings.h>

#define MAXFILESDIRS    (14)                                                        // Max # of files/directories open.

//
//      Each represents a file or directory.
//
struct _filedirRecord {
    enum { Unused, File, Directory } type;                                          // What each record holds.
    union {
        FILE *file;                                                                 // FatFS file structure
        DIR  *directory;                                                            // Directory object structure.
    } ff;
} fsObject[MAXFILESDIRS];

/**
 * @brief      Initialise the file system wrapper.
 */
void FSInitialise(void) {
    for (int i = 0;i < MAXFILESDIRS;i++) fsObject[i].type = Unused;                 // Set all types to unused.
    FSCDInitialise();                                                               // Initialise the chdir() tracking.
}

/**
 * @brief      Validate a handle and convert it to the appropriate form (DIR or
 *             FIL) as a void.
 *
 * @param[in]  handle       File or Directory Handle
 * @param[in]  isDirectory  if true, expecting a directory, if false, expecting
 *                          a file.
 * @param      fsObjectPtr  pointer to a pointer to store the FIL or DIR
 *                          reference.
 *
 * @return     Error Code or 0
 */
int32_t FSGetValidateHandle(int32_t handle, bool isDirectory,void **fsObjectPtr) {
    if (handle < 0 || handle >= MAXFILESDIRS) return FSERR_BADHANDLE;               // Handle out of range.
    if (fsObject[handle].type == Unused) return FSERR_BADHANDLE;                    // Not actually in use
    if (fsObject[handle].type != (isDirectory ? Directory:File)) return FSERR_TYPE; // Wrong type of handle.
    *fsObjectPtr = (void *)&(fsObject[handle].ff);                                  // Return pointer to file/directory part.
    return 0;
}

/**
 * @brief      Map a FATFS Error code onto a USB Module one.
 *
 * @return     Error code (or 0 if no error)
 */
int32_t FSMapErrorCode(void) {
    int32_t e;
    switch(errno) {
        case 0:
            e = 0;break;
        case ENOENT:
        case ENOTDIR:
            e = FSERR_EXIST;break;
        case EEXIST:
            e = FSERR_FOUND;break;
        case EISDIR:
        case EACCES:
        case EPERM:
        case ENOTEMPTY:
            e = FSERR_DENIED;break;
        case EROFS:
            e = FSERR_PROTECTED;break;
        default:
            e = FSERR_SYSTEM;break;
    }
    return e;
}

/**
 * @brief      The storage (the board's SD card) is a directory on the PC : the current
 *             directory, unless -storage gives another.
 */
const char *storageDirectory = ".";
extern const char *startedDirectory;                                                // /started is this, for the file to start

/**
 * @brief      Is a character allowed in an 8.3 name ?
 */
static bool _IsShortCharacter(char c) {
    return isalnum((unsigned char)c) || strchr("!#$%&'()-@^_`{}~",c) != NULL;
}

/**
 * @brief      Is a name an 8.3 one already ?
 */
static bool _IsShort(const char *name) {
    const char *dot = strrchr(name,'.');
    int base = (dot != NULL) ? dot - name : (int)strlen(name),ext = (dot != NULL) ? (int)strlen(dot + 1) : 0;
    if (base < 1 || base > 8 || ext > 3 || (dot != NULL && ext == 0)) return false;
    for (const char *p = name;*p != '\0';p++) if (p != dot && !_IsShortCharacter(*p)) return false;
    return true;
}

/**
 * @brief      The parts of a long name's 8.3 name, before its number : LONGNA and TXT.
 */
static void _ShortParts(const char *name,char *base,char *ext) {
    const char *dot = strrchr(name,'.');
    int b = 0,e = 0;
    for (const char *p = name;*p != '\0' && (dot == NULL || p < dot) && b < 6;p++) {
        if (*p != ' ' && *p != '.') base[b++] = _IsShortCharacter(*p) ? toupper((unsigned char)*p) : '_';
    }
    for (const char *p = (dot != NULL) ? dot + 1 : "";*p != '\0' && e < 3;p++) {
        if (*p != ' ') ext[e++] = _IsShortCharacter(*p) ? toupper((unsigned char)*p) : '_';
    }
    base[b] = ext[e] = '\0';
}

/**
 * @brief      Make up an 8.3 name for a file, as FAT has : the PC doesn't. Those the same are
 *             numbered in the order they are in the directory.
 *
 * @param[in]  directory  Its directory, on the PC
 * @param[in]  name       Its name
 * @param      shortName  FS_SHORTNAMESIZE + 1 characters
 */
void FSMakeShortName(const char *directory,const char *name,char *shortName) {
    char base[7],ext[4],base2[7],ext2[4];
    int number = 1;
    if (_IsShort(name)) { strcpy(shortName,name);return; }
    _ShortParts(name,base,ext);
    DIR *d = opendir(directory);
    struct dirent *entry;
    while (d != NULL && (entry = readdir(d)) != NULL && strcmp(entry->d_name,name) != 0) {
        if (_IsShort(entry->d_name) || strspn(entry->d_name,".") == strlen(entry->d_name)) continue;
        _ShortParts(entry->d_name,base2,ext2);
        if (strcmp(base,base2) == 0 && strcmp(ext,ext2) == 0) number++;
    }
    if (d != NULL) closedir(d);
    int room = 8 - ((number > 999) ? 5 : (number > 99) ? 4 : (number > 9) ? 3 : 2);
    snprintf(shortName,FS_SHORTNAMESIZE + 1,"%.*s~%d%s%s",room,base,number % 10000,ext[0] ? "." : "",ext);
}

/**
 * @brief      Find a file in a directory, in any case, or by its 8.3 name, as FAT does.
 *
 * @param[in]  directory  The directory, on the PC
 * @param[in]  name       The name wanted
 * @param      found      Its real name, FS_MAXFILENAMESIZE + 1 characters
 *
 * @return     true if it is there.
 */
static bool _FindName(const char *directory,const char *name,char *found) {
    DIR *d = opendir(directory);
    struct dirent *entry;
    bool ok = false;
    while (d != NULL && !ok && (entry = readdir(d)) != NULL) {
        if (strlen(entry->d_name) > FS_MAXFILENAMESIZE) continue;
        ok = strcasecmp(entry->d_name,name) == 0;
        if (!ok && strchr(name,'~') != NULL && !_IsShort(entry->d_name)) {
            char shortName[FS_SHORTNAMESIZE + 1];
            FSMakeShortName(directory,entry->d_name,shortName);
            ok = strcasecmp(shortName,name) == 0;
        }
        if (ok) strcpy(found,entry->d_name);
    }
    if (d != NULL) closedir(d);
    return ok;
}

/**
 * @brief      Preprocess a file or directory name. Names are in the storage directory, and
 *             can have directories in them (games/chess.bas). They can't leave it. As the
 *             board's FAT does, they match in any case.
 *
 * @param      pFileName  pointer to the file name string.
 * @param[in]  isNew      true to leave the last part as it is given : it will be created.
 *
 * @return     true if valid, false if too long, or it has .. in it.
 */
static bool _ProcessName(char **pFileName,bool isNew) {
    static char buffer[600];
    struct stat info;
    char part[FS_MAXFILENAMESIZE + 1],found[FS_MAXFILENAMESIZE + 1];
    char *name = FSCDMapCurrentName(*pFileName);                                    // Make it absolute.
    if (name == NULL) return false;                                                 // Too long.
    int length = snprintf(buffer,sizeof(buffer),"%s",storageDirectory);
    if (startedDirectory != NULL && strncmp(name,"/started",8) == 0 && (name[8] == '/' || name[8] == '\0')) {
        length = snprintf(buffer,sizeof(buffer),"%s",startedDirectory);name += 8;
    }
    if (length >= (int)sizeof(buffer)) return false;
    while (*name != '\0') {
        size_t size = strcspn(name,"/");
        if (size > FS_MAXFILENAMESIZE) return false;
        memcpy(part,name,size);part[size] = '\0';
        name += size;name += strspn(name,"/");
        if (size == 0 || strcmp(part,".") == 0) continue;
        if (strcmp(part,"..") == 0 || strchr(part,'\\') != NULL) return false;
        #ifdef _WIN32
        if (strchr(part,':') != NULL) return false;
        #endif
        if (length + size + 2 > sizeof(buffer)) return false;
        sprintf(buffer + length,"/%s",part);
        if (stat(buffer,&info) != 0 && !(isNew && *name == '\0')) {                 // Not there, so look for it.
            buffer[length] = '\0';
            if (!_FindName(buffer,part,found)) strcpy(found,part);
            if (length + strlen(found) + 2 > sizeof(buffer)) return false;
            sprintf(buffer + length,"/%s",found);
        }
        length = strlen(buffer);
    }
    *pFileName = buffer;
    return true;
}

bool FSProcessFileName(char **pFileName) { return _ProcessName(pFileName,false); }
bool FSProcessNewName(char **pFileName) { return _ProcessName(pFileName,true); }

/**
 * @brief      Allocate a record to be used to hold a file or directory object
 *
 * @param[in]  isDirectory  true for directory, false for file
 *
 * @return     handle of the record to used or an error if none available.
 */
int32_t FSAllocateRecord(bool isDirectory) {
    for (int32_t i = 0;i < MAXFILESDIRS;i++) {
        if (fsObject[i].type == Unused) {
            fsObject[i].type = isDirectory ? Directory : File;
            return i;
        }
    }
    return FSERR_TOOMANY;
}

/**
 * @brief      Free a record in the file/directory structure.
 *
 * @param[in]  handle  The handle
 */
void FSFreeRecord(int32_t handle) {
    fsObject[handle].type = Unused;
}

/**
 * @brief      Start the storage : in the runtime, the storage directory the runtime is run
 *             from (source/runtime/storage).
 */
void STGInitialise(void) {
    static bool isInitialised = false;
    if (isInitialised) return;
    isInitialised = true;
    FSInitialise();
}

/**
 * @brief      The storage directory is always there.
 *
 * @return     true
 */
bool STGIsAvailable(void) {
    return true;
}

/**
 * @brief      The board's LED flashes for this. A PC has none.
 */
void STGLoading(void) {}
