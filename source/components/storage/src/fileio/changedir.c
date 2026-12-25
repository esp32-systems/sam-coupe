// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      changedir.c
//      Purpose :   Change directory code.
//      Date :      4th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "storage_module.h"

#define MAXDIRSIZE      (255)                                                       // Max size of complete path
#define MAXFILESIZE     (128)                                                       // Max size of file name / directory name.

static char current[MAXDIRSIZE+1] = "/";                                            // The current directory.
static int32_t _FSChangeDirectorySingle(char *change);

/**
 * @brief      Initialise the CWD system
 */
void FSCDInitialise(void) {
    strcpy(current,"/");                                                            // Back to the root directory.
}

/**
 * @brief      Access the current directory
 *
 * @return     Directory name as string
 */
char *FSGetCurrentDirectory(void) {
    return current;    
}

/**
 * @brief      Given a file or directory name, which may be absolute or
 *             relative, convert to absolute
 *
 * @param      name  The file Name
 *
 * @return     Processed file name, NULL if the result is too long.
 */
char *FSCDMapCurrentName(char *name) {
    static char mapBuffer[MAXDIRSIZE+MAXFILESIZE+3];                                // Buffer for the final file name.
    if (*name == '/') return name;                                                  // The name is already an absolute path as it starts with /
    int size = snprintf(mapBuffer,sizeof(mapBuffer),"%s/%s",current[1] ? current : "",name); // Build the name from the CWD and the stub.
    if (size < 0 || size >= (int)sizeof(mapBuffer)) return NULL;                    // It's a retrocomputer, we aren't having massive file names.
    return mapBuffer;
}

/**
 * @brief      Change the current working directory
 *
 * @param      newDir  Directory, which could be absolute or relative
 *
 * @return     Error codes.
 */
int32_t FSChangeDirectory(char *newDir) {
    char changeDir[MAXFILESIZE+1];
    uint32_t cd = 0;
    if (*newDir == '/') {                                                           // Absolute path, so back to the root
        strcpy(current,"/");
    }
    while (*newDir == '/') newDir++;                                                // Skip any leading slashes.

    while (*newDir != '\0') {                                                       // Finished each directory change ?
        cd = 0;
        while (*newDir != '\0' && *newDir != '/') {                                 // While not read in complete subsection 
            if (cd == MAXFILESIZE) return FSERR_BADNAME;                            // Name is too long.
            changeDir[cd++] = *newDir++;                                            // Copy it in.
        }
        changeDir[cd] = '\0';                                                       // Make ASCIIZ
        int32_t err = _FSChangeDirectorySingle(changeDir);                          // Do that single change.
        if (err != 0) return err;
        while (*newDir == '/') newDir++;                                            // Skip any leading slashes.
    }
    return 0;
}

/**
 * @brief      Make a single change to the current directory.
 *
 * @param      change  Change : new directory, ..  or .
 *
 * @return     Error code.
 */
static int32_t _FSChangeDirectorySingle(char *change) {
    if (strcmp(change,".") == 0) {                                                  // . doesn't change anything at all.
        return 0;
    }

    if (strcmp(change,"..") == 0) {                                                 // .. goes up one level.
        if (strlen(current) == 1) return FSERR_EXIST;                               // Already at the top.
        char *p = current+strlen(current)-1;                                        // Last character.
        while (*p != '/') p--;                                                      // Find the previous /
        *p = '\0';                                                                  // Chop it
        if (current == p) strcpy(current,"/");                                      // Back at root.
        return 0;
    }

    if (strlen(current)+1+strlen(change) > MAXDIRSIZE) return FSERR_BADNAME;        // Whole thing is too long.

    char *remove = current+strlen(current);                                         // So we can delete it if it is bad.
    if (strlen(current) > 1) strcat(current,"/");                                   // Not at root.
    strcat(current,change);
    int32_t h = FSOpenDirectory(current);                                           // Try to open it.
    if (h < 0) {                                                                    // Failed, probably directory not found.
        *remove = '\0';                                                             // Fix current back
        return h;
    }
    FSCloseDirectory(h);
    return 0;
}

