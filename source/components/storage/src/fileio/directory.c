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

#include "storage_module.h"
#include "storage_module_local.h"

/**
 * @brief      Open a directory for reading
 *
 * @param      dirName  Directory name to open
 *
 * @return     Error code (-ve) Directory Handle (+ve, 0)
 */
int32_t FSOpenDirectory(char *dirName) {
    CHECKFSAVAILABLE();                                                             // Storage available ?
    FF_DIR *pDir;
    if (!FSProcessFileName(&dirName)) return FSERR_BADNAME;                         // Validate name
    int32_t newHandle = FSAllocateRecord(true);                                     // Allocate directory record
    if (newHandle < 0) return newHandle;                                            // Failed for some reason (probably too many open)
    int32_t err = FSGetValidateHandle(newHandle,true,(void **)&pDir);               // Validate the handle and get the directory object.
    if (err != 0) LOG("Failure !!");
    FRESULT fr = f_opendir(pDir,dirName);                                           // Open for reading.
    if (fr != FR_OK) {                                                              // Did it fail ?
        FSFreeRecord(newHandle);                                                    // If so don't need the new record
        return FSMapErrorCode(fr);                                                  // Return error code.
    }
    return newHandle;
}

/**
 * @brief      Fill in the structure from FatFs's.
 */
static void _FillInfo(FSOBJECTINFO *fso,const FILINFO *fInfo) {
    strcpy(fso->name,fInfo->fname);
    fso->isDirectory = (fInfo->fattrib & AM_DIR) != 0;
    fso->isHidden = (fInfo->fattrib & (AM_HID|AM_SYS)) != 0;
    fso->isProtected = (fInfo->fattrib & AM_RDO) != 0;
    fso->size = fInfo->fsize;
    fso->date = fInfo->fdate;fso->time = fInfo->ftime;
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
    FF_DIR *pDir;
    FILINFO fInfo;
    int32_t err = FSGetValidateHandle(handle,true,(void **)&pDir);                  // Validate the handle and get the directory object.
    if (err != 0) return err;
    FRESULT res = f_readdir(pDir,&fInfo);                                           // Read next element.
    if (res != FR_OK) return FSMapErrorCode(res);                                   // All the other error codes (fInfo not valid)
    if (fInfo.fname[0] == 0) return FSERR_EOF;                                      // End of directory read, return EOF.
    if (strlen(fInfo.fname) > FS_MAXFILENAMESIZE) return FSERR_BADNAME;             // Name too long for the structure.
    _FillInfo(fso,&fInfo);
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
    CHECKFSAVAILABLE();                                                             // Storage available ?
    FILINFO fInfo;
    if (!FSProcessFileName(&fileName)) return FSERR_BADNAME;
    FRESULT res = f_stat(fileName,&fInfo);
    if (res != FR_OK) return FSMapErrorCode(res);
    if (strlen(fInfo.fname) > FS_MAXFILENAMESIZE) return FSERR_BADNAME;
    _FillInfo(fso,&fInfo);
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
    CHECKFSAVAILABLE();                                                             // Storage available ?
    FILINFO fInfo;
    if (!FSProcessFileName(&fileName)) return FSERR_BADNAME;
    FRESULT res = f_stat(fileName,&fInfo);
    if (res != FR_OK) return FSMapErrorCode(res);
    snprintf(shortName,FS_SHORTNAMESIZE + 1,"%.12s",fInfo.altname[0] != '\0' ? fInfo.altname : fInfo.fname);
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
    FF_DIR *pDir;
    int32_t err = FSGetValidateHandle(handle,true,(void **)&pDir);                  // Validate the handle and get the directory object.
    if (err != 0) return err;
    FRESULT res = f_closedir(pDir);                                                 // Close it,
    FSFreeRecord(handle);                                                           // free up the handle,
    return FSMapErrorCode(res);                                                     // and return mapped error code.
}
