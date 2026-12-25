// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      directory.c
//      Purpose :   Directory functions
//      Date :      4th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "runtime.h"
#include "sys/stat.h"
#include "dirent.h"
#include "errno.h"
#include <time.h>

#ifdef _WIN32
//
//      Windows (MinGW) has no fstatat() or dirfd(), so the directory names are kept to stat()
//      each entry by its full name.
//
#define MAXDIRPATHS     (14)                                                        // As MAXFILESDIRS in filesupport.c
static char dirPath[MAXDIRPATHS][FS_MAXFILENAMESIZE*2+2];
#endif

/**
 * @brief      Open a directory for reading
 *
 * @param      dirName  Directory name to open
 *
 * @return     Error code (-ve) Directory Handle (+ve, 0)
 */
int32_t FSOpenDirectory(char *dirName) {
    CHECKFSAVAILABLE();                                                             // Storage available ?
    DIR **ppDir;
    if (!FSProcessFileName(&dirName)) return FSERR_BADNAME;                         // Validate name
    int32_t newHandle = FSAllocateRecord(true);                                     // Allocate directory record
    if (newHandle < 0) return newHandle;                                            // Failed for some reason (probably too many open)
    int32_t err = FSGetValidateHandle(newHandle,true,(void **)&ppDir);              // Validate the handle and get the directory object.
    if (err != 0) LOG("Failure !!");
    *ppDir = opendir(dirName);                                                      // Open for reading.
    if (*ppDir == NULL) {                                                           // Did it fail ?
        FSFreeRecord(newHandle);                                                    // If so don't need the new record
        return FSMapErrorCode();                                                    // Return error code.
    }
    #ifdef _WIN32
    if (newHandle < MAXDIRPATHS) snprintf(dirPath[newHandle],sizeof(dirPath[0]),"%s",dirName);
    #endif
    return newHandle;
}

/**
 * @brief      Fill in the structure, with what the board's FAT would say.
 */
static void _FillInfo(FSOBJECTINFO *fso,const char *name,const struct stat *info) {
    strcpy(fso->name,name);
    fso->isDirectory = S_ISDIR(info->st_mode);
    fso->isHidden = false;
    fso->isProtected = !S_ISDIR(info->st_mode) && (info->st_mode & S_IWUSR) == 0;
    fso->size = fso->isDirectory ? 0 : (info->st_size > UINT32_MAX ? UINT32_MAX : (uint32_t)info->st_size);
    struct tm *t = localtime(&info->st_mtime);
    fso->date = (t->tm_year < 80) ? 0x21 : ((t->tm_year - 80) << 9) | ((t->tm_mon + 1) << 5) | t->tm_mday;
    fso->time = (t->tm_hour << 11) | (t->tm_min << 5) | (t->tm_sec / 2);
}

/**
 * @brief      Read the next directory record. Note this is not sorted.
 *
 * @param[in]  handle  Directory handle
 * @param      fso     Pointer to an information structure
 *
 * @return     0 or error code. FSERR_BADNAME if the name is longer than
 *             FS_MAXFILENAMESIZE ; reading again continues with the next entry.
 */
int32_t FSReadDirectory(int32_t handle,FSOBJECTINFO *fso) {
    CHECKFSAVAILABLE();                                                             // Storage available ?
    DIR **ppDir;
    int32_t err = FSGetValidateHandle(handle,true,(void **)&ppDir);                 // Validate the handle and get the directory object.
    if (err != 0) return err;
    errno = 0;                                                                      // So end of directory can be told from an error.
    struct dirent *next = readdir(*ppDir);                                          // Read next entry.
    if (next == NULL) {                                                             // Read failed.
        if (errno == 0 || errno == EAGAIN) return FSERR_EOF;                        // End of directory
        return FSMapErrorCode();                                                    // All other errors.
    }
    if (strlen(next->d_name) > FS_MAXFILENAMESIZE) return FSERR_BADNAME;            // Name too long for the structure.
    struct stat info;
    #ifdef _WIN32
    char fullName[sizeof(dirPath[0])+FS_MAXFILENAMESIZE+2];
    snprintf(fullName,sizeof(fullName),"%s/%s",handle < MAXDIRPATHS ? dirPath[handle] : ".",next->d_name);
    if (stat(fullName,&info) != 0) return FSMapErrorCode();                         // Get its details, by its full name.
    #else
    if (fstatat(dirfd(*ppDir),next->d_name,&info,0) != 0) return FSMapErrorCode();  // Get its details, relative to the directory.
    #endif
    _FillInfo(fso,next->d_name,&info);
    return 0;
}

/**
 * @brief      Close directory read
 *
 * @param[in]  handle  File System Object handle
 *
 * @return     0 or error code.
 */
int32_t FSCloseDirectory(int32_t handle) {
    DIR **ppDir;
    int32_t err = FSGetValidateHandle(handle,true,(void **)&ppDir);                 // Validate the handle and get the directory object.
    if (err != 0) return err;
    FSFreeRecord(handle);                                                           // Free up the handle.
    if (closedir(*ppDir) != 0) return FSMapErrorCode();                             // Close it : errno only if it failed.
    return 0;
}

/**
 * @brief      Get the details of a file or directory (not the root).
 *
 * @param      fileName  Its name
 * @param      fso       Pointer to an information structure
 *
 * @return     0 or error code
 */
int32_t FSStatus(char *fileName,FSOBJECTINFO *fso) {
    struct stat info;
    if (!FSProcessFileName(&fileName)) return FSERR_BADNAME;
    if (stat(fileName,&info) != 0) return FSMapErrorCode();
    char *name = strrchr(fileName,'/');
    _FillInfo(fso,name != NULL ? name + 1 : fileName,&info);
    return 0;
}

/**
 * @brief      Get a file's 8.3 name.
 *
 * @param      fileName   Its name
 * @param      shortName  FS_SHORTNAMESIZE + 1 characters
 *
 * @return     0 or error code
 */
int32_t FSGetShortName(char *fileName,char *shortName) {
    char directory[600];
    if (!FSProcessFileName(&fileName)) return FSERR_BADNAME;
    snprintf(directory,sizeof(directory),"%s",fileName);
    char *name = strrchr(directory,'/');
    if (name == NULL) return FSERR_BADNAME;
    *name = '\0';
    FSMakeShortName(directory,name + 1,shortName);
    return 0;
}
