// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      file.c
//      Purpose :   File functions
//      Date :      4th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "storage_module.h"
#include "storage_module_local.h"

/**
 * @brief      Open file. The file must already exist, opens in read or write
 *             mode with the file position at the start of the file.
 *
 * @param      fileName  File to open
 *
 * @return     Error code (-ve) Handle (+ve or zero)
 */
int32_t FSOpen(char *fileName) { return FSOpenMode(fileName,FSMODE_READ|FSMODE_WRITE); }

/**
 * @brief      Open or create a file.
 *
 * @param      fileName  File to open
 * @param[in]  mode      FSMODE_ values, added together
 *
 * @return     Error code (-ve) Handle (+ve or zero)
 */
int32_t FSOpenMode(char *fileName,int mode) {
    CHECKFSAVAILABLE();                                                             // Storage available ?
    FIL *pFile;
    if (!FSProcessFileName(&fileName)) return FSERR_BADNAME;                        // Validate name
    int32_t newHandle = FSAllocateRecord(false);                                    // Allocate file record
    if (newHandle < 0) return newHandle;                                            // Failed for some reason (probably too many open)
    int32_t err = FSGetValidateHandle(newHandle,false,(void **)&pFile);             // Validate the handle and get the file object.
    if (err != 0) LOG("Failure !!");
    BYTE access = 0;
    if (mode & FSMODE_READ) access |= FA_READ;
    if (mode & FSMODE_WRITE) access |= FA_WRITE;
    if (mode & FSMODE_CREATE) access |= FA_CREATE_ALWAYS;
    if (mode & FSMODE_NEW) access |= FA_CREATE_NEW;
    if (mode & FSMODE_APPEND) access |= FA_OPEN_APPEND;
    FRESULT fr = f_open(pFile,fileName,access);
    if (fr != FR_OK) {                                                              // Did it fail ?
        FSFreeRecord(newHandle);                                                    // If so don't need the new record
        return FSMapErrorCode(fr);                                                  // Return error code.
    }
    return newHandle;
}

/**
 * @brief      Read some data from the file
 *
 * @param[in]  handle  File Handle
 * @param      data    Buffer for data
 * @param[in]  size    Amount of data to read in.
 *
 * @return     -ve error code, +ve amount of data actually read in.
 */
int32_t FSRead(int32_t handle,void *data,uint32_t size) {
    CHECKFSAVAILABLE();                                                             // Storage available ?
    FIL *pFile;
    UINT readBytes;
    int32_t err = FSGetValidateHandle(handle,false,(void **)&pFile);                // Validate the handle and get the file object.
    if (err != 0) return err;
    STGLoading();
    FRESULT fr = f_read(pFile,data,size,&readBytes);                                // Do the read.
    if (fr != FR_OK) return FSMapErrorCode(fr);                                     // Failed somehow.
    return (int32_t)readBytes;                                                      // Return the number of bytes read.
}

/**
 * @brief      Write some data to the file
 *
 * @param[in]  handle  File Handle
 * @param      data    Buffer for data
 * @param[in]  size    Amount of data to write out
 *
 * @return     -ve error code, +ve amount of data actually written out.
 */
int32_t FSWrite(int32_t handle,void *data,uint32_t size) {
    CHECKFSAVAILABLE();                                                             // Storage available ?
    FIL *pFile;
    UINT writeBytes;
    int32_t err = FSGetValidateHandle(handle,false,(void **)&pFile);                // Validate the handle and get the file object.
    if (err != 0) return err;
    FRESULT fr = f_write(pFile,data,size,&writeBytes);                              // Do the write.
    if (fr != FR_OK) return FSMapErrorCode(fr);                                     // Failed somehow.
    return (int32_t)writeBytes;                                                     // Return the number of bytes written.
}

/**
 * @brief      Move the current file position.
 *
 * @param[in]  handle    File handle
 * @param[in]  position  New position in file.
 *
 * @return     0 or error if -ve
 */
int32_t FSSeek(int32_t handle,uint32_t position) {
    CHECKFSAVAILABLE();                                                             // Storage available ?
    FIL *pFile;
    int32_t err = FSGetValidateHandle(handle,false,(void **)&pFile);                // Validate the handle and get the file object.
    if (err != 0) return err;
    return FSMapErrorCode(f_lseek(pFile,position));                                 // Try to do the move.
}

/**
 * @brief      Get the current file position.
 *
 * @param[in]  handle  File handle
 *
 * @return     Position in the file, error if -ve.
 */
int32_t FSTell(int32_t handle) {
    CHECKFSAVAILABLE();                                                             // Storage available ?
    FIL *pFile;
    uint32_t err = FSGetValidateHandle(handle,false,(void **)&pFile);               // Validate the handle and get the file object.
    if (err != 0) return err;
    uint32_t pos = f_tell(pFile);                                                   // Return the position or error
    return (pos < 0) ? FSMapErrorCode(pos) : pos;
}

/**
 * @brief      Close the file
 *
 * @param[in]  handle  File Handle
 *
 * @return     0 or error if -ve
 */
int32_t FSClose(int32_t handle) {
    CHECKFSAVAILABLE();                                                             // Storage available ?
    FIL *pFile;
    int32_t err = FSGetValidateHandle(handle,false,(void **)&pFile);                // Validate the handle and get the file object.
    if (err != 0) return err;
    #if FF_USE_FASTSEEK
    free(pFile->cltbl);                                                             // (FSFastSeek's)
    #endif
    FRESULT fr = f_close(pFile);
    FSFreeRecord(handle);                                                           // Free up the handle.
    return FSMapErrorCode(fr);
}

/**
 * @return     The size of an open file, or an error if -ve.
 */
int32_t FSSize(int32_t handle) {
    CHECKFSAVAILABLE();                                                             // Storage available ?
    FIL *pFile;
    int32_t err = FSGetValidateHandle(handle,false,(void **)&pFile);
    return (err != 0) ? err : (int32_t)f_size(pFile);
}

/**
 * @brief      Have everything written so far really on the card.
 */
int32_t FSSync(int32_t handle) {
    CHECKFSAVAILABLE();                                                             // Storage available ?
    FIL *pFile;
    int32_t err = FSGetValidateHandle(handle,false,(void **)&pFile);
    return (err != 0) ? err : FSMapErrorCode(f_sync(pFile));
}

/**
 * @brief      Make seeking quick in a big file, by keeping a list of where its parts are. (Otherwise
 *             FatFs follows the chain of clusters from the start.) It mustn't be made bigger after this.
 *
 * @return     0 or error if -ve : it still works, slowly.
 */
int32_t FSFastSeek(int32_t handle) {
    CHECKFSAVAILABLE();                                                             // Storage available ?
    FIL *pFile;
    int32_t err = FSGetValidateHandle(handle,false,(void **)&pFile);
    if (err != 0) return err;
    #if FF_USE_FASTSEEK
    const int size = 256;                                                           // (Enough for 127 pieces)
    if (pFile->cltbl != NULL) return 0;
    DWORD *list = malloc(size * sizeof(DWORD));
    if (list == NULL) return FSERR_SYSTEM;
    list[0] = size;pFile->cltbl = list;
    const FRESULT fr = f_lseek(pFile,CREATE_LINKMAP);
    if (fr != FR_OK) { pFile->cltbl = NULL;free(list); }                            // (It is in too many.)
    return FSMapErrorCode(fr);
    #else
    return 0;
    #endif
}
