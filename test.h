/**************************************************************
* GitHub-Name:: code-Wolfe, cheeto2003, agge3, kpowkitty
* Project:: Basic File System
*
* File:: test.h
*
* Description:: Definitions for test suite.
*
**************************************************************/

#ifndef _TEST_H
#define _TEST_H

#include "b_io.h"
#include "fat.h"
#include "rootfs.h"
#include "types.h"
#include "vcb.h"

// private globals we expose for testing
extern int startup;
extern b_fcb fcbArray[MAXFCBS];

int TEST_Init(void);
int TEST_Freespace(void);
int TEST_Dirent(void);
int TEST_Mkdir(void);
int TEST_ParsePath(void);
int TEST_CleanCWD(void);
int TEST_Rmdir(void);
int TEST_Delete(void);
int TEST_DirUpdate(void);
int TEST_TraverseFat(void);
int TEST_B_io(void);
int TEST_DirExtend(void);
int TEST_DirTrim(void);

int TEST_WriteData(void);
int TEST_ReadData(void);
int TEST_FreeGrow(void);
int TEST_FreeShrink(void);
int TEST_TimeConversion(void);
int TEST_OpenDir(void);
int TEST_B_cp(void);
int TEST_Fs_MvRmDel(void);

// int TEST_Fs_GetDirName(void);	// xxx unimpl

int TEST_Mock1(void);

/**
 * Mock of commands used for final hexdump (it simulates user shell commands).
 */
int MOCK_Final(void);

#endif // _TEST_H
