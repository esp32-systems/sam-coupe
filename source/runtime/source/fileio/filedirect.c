// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      filedirect.c
//      Purpose :   Operations on complete files/directories (e.g. no open/close)
//      Date :      4th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "runtime.h"
#include <sys/stat.h>
#ifndef _WIN32
#include <sys/statvfs.h>
#endif

/**
 * @brief      Create a new file, deleting the old one if it exists.
 *
 * @param      fileName  File Name to create
 *
 * @return     error code or 0
 */
int32_t FSCreate(char *fileName) {
    CHECKFSAVAILABLE();                                                             // Storage available ?
    FILE *fil;
    if (!FSProcessFileName(&fileName)) return FSERR_BADNAME;
    unlink(fileName);                                                               // Delete any existing file.
    fil = fopen(fileName,"w");                                                      // Try to create it.
    if (fil == NULL) return FSMapErrorCode();                                       // We couldn't for some reason.
    fclose(fil);                                                                    // Close it straight away.
    return 0;
}

/**
 * @brief      Delete a file if it exists.
 *             
 * @param      fileName  File Name to delete
 *
 * @return     0 
 */
int32_t FSDelete(char *fileName) {
    CHECKFSAVAILABLE();                                                             // Storage available ?
    if (!FSProcessFileName(&fileName)) return FSERR_BADNAME;
    unlink(fileName);
    return 0;
}

/**
 * @brief      Rename (or move) a file or directory.
 *
 * @param      oldName  Its name
 * @param      newName  The new name, which must not exist
 *
 * @return     error code or 0
 */
int32_t FSRename(char *oldName,char *newName) {
    CHECKFSAVAILABLE();                                                             // Storage available ?
    char old[600];
    struct stat info,oldInfo;
    if (!FSProcessFileName(&oldName)) return FSERR_BADNAME;
    if (strlen(oldName) >= sizeof(old)) return FSERR_BADNAME;
    strcpy(old,oldName);                                                            // (The name is in a static buffer.)
    if (stat(old,&oldInfo) != 0) return FSMapErrorCode();
    char *existing = newName;                                                       // It must not be there, but it can be the
    if (!FSProcessFileName(&existing)) return FSERR_BADNAME;                        // same file, to change its name's case.
    if (stat(existing,&info) == 0 && info.st_ino != oldInfo.st_ino) return FSERR_FOUND;
    if (!FSProcessNewName(&newName)) return FSERR_BADNAME;
    if (rename(old,newName) != 0) return FSMapErrorCode();
    return 0;
}

/**
 * @brief      Create a directory, ignored if it already exists.
 *
 * @param      dirName  Directory to create
 *
 * @return     error code or 0.
 */
int32_t FSCreateDirectory(char *dirName) {
    CHECKFSAVAILABLE();                                                             // Storage available ?
    if (!FSProcessFileName(&dirName)) return FSERR_BADNAME;
    #ifdef _WIN32
    int r = mkdir(dirName);                                                         // Windows (MinGW) has no permissions argument.
    #else
    int r = mkdir(dirName,0755);
    #endif
    if (r == 0 || errno == EEXIST) return 0;                                        // (errno only means anything when it
    return FSMapErrorCode();                                                        // failed.) Ignore exist errors.
}

/**
 * @brief      Delete a directory if it exists
 *
 * @param      dirName  Directory to delete
 *
 * @return     error code or 0.
 */
int32_t FSDeleteDirectory(char *dirName) {
    CHECKFSAVAILABLE();                                                             // Storage available ?
    if (!FSProcessFileName(&dirName)) return FSERR_BADNAME;
    rmdir(dirName);
    return 0;
}

/**
 * @brief      Delete a file, or an empty directory.
 *
 * @param      fileName  Its name
 *
 * @return     error code or 0 : unlike FSDelete(), it says if it couldn't.
 */
int32_t FSRemove(char *fileName) {
    struct stat info;
    if (!FSProcessFileName(&fileName)) return FSERR_BADNAME;
    if (stat(fileName,&info) != 0) return FSMapErrorCode();
    int r = S_ISDIR(info.st_mode) ? rmdir(fileName) : unlink(fileName);
    return (r == 0) ? 0 : FSMapErrorCode();
}

/**
 * @brief      Make a file read only, or not.
 *
 * @return     error code or 0
 */
int32_t FSProtect(char *fileName,bool on) {
    struct stat info;
    if (!FSProcessFileName(&fileName)) return FSERR_BADNAME;
    if (stat(fileName,&info) != 0) return FSMapErrorCode();
    const mode_t mode = info.st_mode & 07777;
    if (S_ISDIR(info.st_mode)) return 0;                                            // (On the PC it would mean something else)
    return (chmod(fileName,on ? (mode & ~0222) : (mode | S_IWUSR)) == 0) ? 0 : FSMapErrorCode();
}

/**
 * @return     The room left, in K.
 */
uint32_t FSFreeSpace(void) {
    #ifdef _WIN32
    return 0;
    #else
    struct statvfs info;
    if (statvfs(storageDirectory,&info) != 0) return 0;
    const uint64_t k = (uint64_t)info.f_bavail * info.f_frsize / 1024;
    return k > UINT32_MAX ? UINT32_MAX : k;
    #endif
}
