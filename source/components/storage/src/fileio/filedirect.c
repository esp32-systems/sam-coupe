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

#include "storage_module.h"
#include "storage_module_local.h"

/**
 * @brief      Create a new file, deleting the old one if it exists.
 *
 * @param      fileName  File Name to create
 *
 * @return     error code or 0
 */
int32_t FSCreate(char *fileName) {
    CHECKFSAVAILABLE();                                                             // Storage available ?
    FIL fil;
    if (!FSProcessFileName(&fileName)) return FSERR_BADNAME;
    f_unlink(fileName);                                                             // Delete any existing file.
    FRESULT res = f_open(&fil,fileName,FA_CREATE_ALWAYS);                           // Try to create it.
    if (res != FR_OK) return FSMapErrorCode(res);                                   // We couldn't for some reason.
    f_close(&fil);                                                                  // Close it straight away.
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
    f_unlink(fileName);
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
    char old[520];
    if (!FSProcessFileName(&oldName)) return FSERR_BADNAME;
    if (strlen(oldName) >= sizeof(old)) return FSERR_BADNAME;
    strcpy(old,oldName);                                                            // (The name is in a static buffer.)
    if (!FSProcessFileName(&newName)) return FSERR_BADNAME;
    FRESULT res = f_rename(old,newName);
    return (res == FR_OK) ? 0 : FSMapErrorCode(res);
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
    FRESULT res = f_mkdir(dirName);
    if (res  == FR_EXIST) return 0;                                                 // Ignore exist errors.
    return FSMapErrorCode(res);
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
    f_unlink(dirName);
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
    CHECKFSAVAILABLE();                                                             // Storage available ?
    if (!FSProcessFileName(&fileName)) return FSERR_BADNAME;
    return FSMapErrorCode(f_unlink(fileName));
}

/**
 * @brief      Make a file read only, or not.
 *
 * @return     error code or 0
 */
int32_t FSProtect(char *fileName,bool on) {
    CHECKFSAVAILABLE();                                                             // Storage available ?
    if (!FSProcessFileName(&fileName)) return FSERR_BADNAME;
    return FSMapErrorCode(f_chmod(fileName,on ? AM_RDO : 0,AM_RDO));
}

/**
 * @return     The room left, in K. The first time is slow if the card doesn't say.
 */
uint32_t FSFreeSpace(void) {
    FATFS *fs;
    DWORD clusters;
    if (!STGIsAvailable() || f_getfree(STG_DRIVE,&clusters,&fs) != FR_OK) return 0;
    #if FF_MAX_SS != FF_MIN_SS
    const uint64_t sector = fs->ssize;
    #else
    const uint64_t sector = FF_MAX_SS;
    #endif
    return (uint64_t)clusters * fs->csize * sector / 1024;
}
