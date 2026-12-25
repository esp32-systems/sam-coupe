// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      common.c
//      Purpose :   Common code
//      Date :      4th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include <runtime.h>

#define MAX_UPDATE_FUNCS    (8)

static COMUPDATEFUNCTION updateFunctions[MAX_UPDATE_FUNCS];                         // Update functions
static uint32_t updateFunctionCount = 0;

/**
 * @brief      Dummy initialise
 */
void COMInitialise(void) {
}

/**
 * @brief      Get elapsed time since start
 *
 * @return     time in 1khz ticks
 */
uint32_t COMClock(void) {
    return (uint32_t)SDL_GetTicks();                                                // SDL3 returns 64 bits.
}

/**
 * @brief      Get elapsed time since start, in microseconds
 *
 * @return     time in 1MHz ticks
 */
uint64_t COMClockMicroseconds(void) {
    return SDL_GetTicksNS() / 1000;
}

/**
 * @brief      Delay for a given time period, updating in the background.
 *
 * @param[in]  ms    The milliseconds
 */
void COMWait(uint32_t ms) {
    uint32_t endTime = COMClock() + ms;
    while (COMClock() < endTime && COMAppRunning()) {
        COMUpdate();
    }
}

/**
 * @brief      Register an update function
 *
 * @param[in]  updateFunc  Update function to register
 */
void COMAddUpdateFunction(COMUPDATEFUNCTION updateFunc) {
    if (updateFunctionCount < MAX_UPDATE_FUNCS) {
        updateFunctions[updateFunctionCount++] = updateFunc;
    }
}

/**
 * @brief      Update the various systems, and Yield for SDL.
 */
void COMUpdate(void) {
    for (int i = 0;i < updateFunctionCount;i++) {
        (*updateFunctions[i])();
    }
    SYSYield();
}

/**
 * @brief      The tasks' times : the runtime has none.
 */
int COMGetTaskTimes(COMTASKTIME *times,int max) {
    return 0;
}

/**
 * @brief      Print string on debug log.
 *
 * @param      format     Format string
 * @param[in]  <unnamed>  Data for format string.
 */
void COMPrint(char *format,...) {
    char buf[128];
    va_list args;
    va_start(args, format);
    vsnprintf(buf, 128, format, args);
    COMWrite(buf);COMWrite("\n");
    va_end(args);
}

/**
 * @brief      Write a string to the log.
 *
 * @param      s     string to write.
 */
void COMWrite(char *s) {
    fputs(s,stdout);                                                                // Not printf : a % in the text would be a format.
}

/**
 * @brief      Report an error
 *
 * @param      msg       Error message
 * @param[in]  line      Line number
 * @param      fileName  Source file
 */
void COMError(char *msg,int line,char *fileName) {
    COMPrint("[ERROR] %s (%s:%d)",msg,fileName,line);
    exit(-1);
}

/**
 * @brief      Return the free system memory. The runtime cannot measure this, so it
 *             returns what the testvdp app has on the board : the SRAM between the end of
 *             .bss and the stack (0x20080000 - __bss_end__). An app with more data
 *             of its own will have a little less on the board.
 *
 * @return     Free bytes of memory.
 */
uint32_t COMGetFreeSystemMemory(void) {
    return 576000;                                                                  // About what the board has.
}

/**
 * @brief      Get Platform Name
 *
 * @return     Platform Name
 */
char *COMPlatformName(void) {
    return "Runtime";
}

static int argumentCount = 0;
static char **arguments = NULL;

/**
 * @brief      Keep the command line, for the application.
 */
void SYSSetArguments(int argc,char *argv[]) {
    argumentCount = argc - 1;arguments = argv + 1;
}

/**
 * @return     The number of command line arguments (after the program's name).
 */
int COMArgumentCount(void) {
    return argumentCount;
}

/**
 * @return     Argument n (0 is the first after the program's name), or NULL.
 */
char *COMArgument(int n) {
    return (n >= 0 && n < argumentCount) ? arguments[n] : NULL;
}

