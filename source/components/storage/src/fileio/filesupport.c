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

#include "storage_module.h"
#include "storage_module_local.h"

#define MAXFILESDIRS    (14)                                                        // Max # of files/directories open.

//
//      Each represents a file or directory.
//
struct _filedirRecord {
    enum { Unused, File, Directory } type;                                          // What each record holds.
    void *object;                                                                   // Its FIL or FF_DIR. They are allocated, as a FIL
                                                                                    // has a sector (4K) in it.
} fsObject[MAXFILESDIRS];

/**
 * @brief      Initialise the file system wrapper.
 */
void FSInitialise(void) {
    for (int i = 0;i < MAXFILESDIRS;i++) fsObject[i].type = Unused;                 // Set all file/dir records to unused.
}

/**
 * @brief      Validate a handle and convert it to the appropriate form (FF_DIR or
 *             FIL) as a void.
 *
 * @param[in]  handle       File or Directory Handle
 * @param[in]  isDirectory  if true, expecting a directory, if false, expecting
 *                          a file.
 * @param      fsObjectPtr  pointer to a pointer to store the FIL or FF_DIR
 *                          reference.
 *
 * @return     Error Code or 0
 */
int32_t FSGetValidateHandle(int32_t handle, bool isDirectory,void **fsObjectPtr) {
    if (handle < 0 || handle >= MAXFILESDIRS) return FSERR_BADHANDLE;               // Handle out of range.
    if (fsObject[handle].type == Unused) return FSERR_BADHANDLE;                    // Not actually in use
    if (fsObject[handle].type != (isDirectory ? Directory:File)) return FSERR_TYPE; // Wrong type of handle.
    *fsObjectPtr = fsObject[handle].object;                                         // Return pointer to file/directory part.
    return 0;
}

/**
 * @brief      Map a FATFS Error code onto a USB Module one.
 *
 * @param[in]  res   result of FATFS operation
 *
 * @return     Error code (or 0 if no error)
 */
int32_t FSMapErrorCode(FRESULT res) {
    int code = FSERR_SYSTEM;                                                        // Default for all the odd stuff.
    switch(res) {
        case FR_OK:
            code = 0;break;
        case FR_NO_FILE:             
        case FR_NO_PATH:             
            code = FSERR_EXIST;break;

        case FR_EXIST:               
            code = FSERR_FOUND;break;

        case FR_DISK_ERR:
        case FR_NOT_READY:
        case FR_NO_FILESYSTEM:
            #ifndef RUNTIME
            { extern void STGReportError(void);STGReportError(); }
            #endif
            code = FSERR_STORAGE;break;

        case FR_INVALID_NAME:        
            code = FSERR_BADNAME;break;

        case FR_DENIED:              
        case FR_LOCKED:
            code = FSERR_DENIED;break;

        case FR_WRITE_PROTECTED:     
            code = FSERR_PROTECTED;break;

        default:
            code = FSERR_SYSTEM;break;
        }
    return code;
}

/**
 * @brief      Preprocess a file or directory name
 *
 * @param      pFileName  pointer to the file name string.
 *
 * @return     true if valid, false if too long.
 */
bool FSProcessFileName(char **pFileName) {
    *pFileName = FSCDMapCurrentName(*pFileName);
    return *pFileName != NULL;
}

/**
 * @brief      Allocate a record to be used to hold a file or directory object
 *
 * @param[in]  isDirectory  true for directory, false for file
 *
 * @return     handle of the record to used or an error if none available.
 */
int32_t FSAllocateRecord(bool isDirectory) {
    for (int32_t i = 0;i < MAXFILESDIRS;i++) {                                      // Scan through looking for a blank
        if (fsObject[i].type == Unused) {
            fsObject[i].object = malloc(isDirectory ? sizeof(FF_DIR) : sizeof(FIL));
            if (fsObject[i].object == NULL) return FSERR_SYSTEM;
            fsObject[i].type = isDirectory ? Directory : File;
            return i;
        }
    }
    return FSERR_TOOMANY;                                                           // Failed to allocate.
}

/**
 * @brief      Free a record in the file/directory structure.
 *
 * @param[in]  handle  The handle
 */
void FSFreeRecord(int32_t handle) {
    free(fsObject[handle].object);
    fsObject[handle].type = Unused;
}

