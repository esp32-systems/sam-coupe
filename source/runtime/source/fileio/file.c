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

#include "runtime.h"
#include <sys/stat.h>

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
    FILE **ppFile;
    if (!FSProcessFileName(&fileName)) return FSERR_BADNAME;                        // Validate name
    struct stat info;
    bool exists = stat(fileName,&info) == 0;
    bool creates = (mode & (FSMODE_CREATE|FSMODE_NEW|FSMODE_APPEND)) != 0;
    if (exists && S_ISDIR(info.st_mode)) return creates ? FSERR_DENIED : FSERR_EXIST; // (What FatFs says.)
    if (exists && (mode & FSMODE_NEW)) return FSERR_FOUND;
    if (!exists && !creates) return FSERR_EXIST;
    const char *how = (!exists || (mode & FSMODE_CREATE)) ? "wb+" : (mode & (FSMODE_WRITE|FSMODE_APPEND)) ? "rb+" : "rb";
    int32_t newHandle = FSAllocateRecord(false);                                    // Allocate file record
    if (newHandle < 0) return newHandle;                                            // Failed for some reason (probably too many open)
    int32_t err = FSGetValidateHandle(newHandle,false,(void **)&ppFile);            // Validate the handle and get the file object.
    if (err != 0) LOG("Failure !!");
    *ppFile = fopen(fileName,how);
    if (*ppFile == NULL) {                                                          // Did it fail ?
        FSFreeRecord(newHandle);                                                    // If so don't need the new record
        return FSMapErrorCode();                                                    // Return error code.
    }
    if (mode & FSMODE_APPEND) fseek(*ppFile,0,SEEK_END);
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
    FILE **ppFile;
    int readBytes;
    int32_t err = FSGetValidateHandle(handle,false,(void **)&ppFile);               // Validate the handle and get the file object.
    if (err != 0) return err;
    fseek(*ppFile,0,SEEK_CUR);                                                      // (C wants this between a write and a read,
    readBytes = fread(data,1,size,*ppFile);                                         // Do the read.
    if (readBytes < 0) return FSMapErrorCode();                                     // Failed somehow.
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
    FILE **ppFile;
    int writeBytes;
    int32_t err = FSGetValidateHandle(handle,false,(void **)&ppFile);               // Validate the handle and get the file object.
    if (err != 0) return err;
    fseek(*ppFile,0,SEEK_CUR);                                                      // or a read and a write.)
    writeBytes = fwrite(data,1,size,*ppFile);                                       // Do the write.
    if (writeBytes < 0) return FSMapErrorCode();                                    // Failed somehow.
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
    FILE **ppFile;
    int32_t err = FSGetValidateHandle(handle,false,(void **)&ppFile);               // Validate the handle and get the file object.
    if (err != 0) return err;
    if (fseek(*ppFile,position,SEEK_SET) != 0) return FSMapErrorCode();             // Try to do the move
    return 0;                                                                       // (errno only means something if it failed).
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
    FILE **ppFile;
    int32_t err = FSGetValidateHandle(handle,false,(void **)&ppFile);               // Validate the handle and get the file object.
    if (err != 0) return err;
    int32_t pos = ftell(*ppFile);                                                   // Return the position or error
    return (pos < 0) ? FSMapErrorCode() : pos;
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
    FILE **ppFile;
    int32_t err = FSGetValidateHandle(handle,false,(void **)&ppFile);               // Validate the handle and get the file object.
    if (err != 0) return err;
    FSFreeRecord(handle);                                                           // Free up the handle.
    if (fclose(*ppFile) != 0) return FSMapErrorCode();                              // (errno only if it failed.)
    return 0;
}

/**
 * @return     The size of an open file, or an error if -ve.
 */
int32_t FSSize(int32_t handle) {
    FILE **ppFile;
    int32_t err = FSGetValidateHandle(handle,false,(void **)&ppFile);
    if (err != 0) return err;
    long position = ftell(*ppFile);
    fseek(*ppFile,0,SEEK_END);
    long size = ftell(*ppFile);
    fseek(*ppFile,position,SEEK_SET);
    return (int32_t)size;
}

/**
 * @brief      Have everything written so far really in the file.
 */
int32_t FSSync(int32_t handle) {
    FILE **ppFile;
    int32_t err = FSGetValidateHandle(handle,false,(void **)&ppFile);
    if (err != 0) return err;
    return (fflush(*ppFile) != 0) ? FSMapErrorCode() : 0;
}

int32_t FSFastSeek(int32_t handle) { return 0; }                                    // (It always is.)
