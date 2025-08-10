/**************************************************************
* GitHub-Name:: code-Wolfe, cheeto2003, agge3, kpowkitty
* Project:: Basic File System
*
* File:: fsshell.h
*
* Description:: Header file to extract fsshell functions into a client
* interface that we can use. Mainly used for TEST API to mock fsshell behavior.
*
**************************************************************/

#ifndef _FSSHELL_H
#define _FSSHELL_H

#include "mfs.h"

// xxx forward declare fdDir - we know we have
typedef struct fdDir fdDir;

// Display files for use by ls command
int displayFiles(fdDir *dirp, int flall, int fllong);

typedef struct dispatch_t {
	char *command;
	int (*func)(int, char **);
	char *description;
} dispatch_t, *dispatch_p;

int cmd_ls(int argcnt, char *argvec[]);
int cmd_cp(int argcnt, char *argvec[]);
int cmd_mv(int argcnt, char *argvec[]);
int cmd_md(int argcnt, char *argvec[]);
int cmd_rm(int argcnt, char *argvec[]);
int cmd_touch(int argcnt, char *argvec[]);
int cmd_cat(int argcnt, char *argvec[]);
int cmd_cp2l(int argcnt, char *argvec[]);
int cmd_cp2fs(int argcnt, char *argvec[]);
int cmd_cd(int argcnt, char *argvec[]);
int cmd_pwd(int argcnt, char *argvec[]);
int cmd_history(int argcnt, char *argvec[]);
int cmd_help(int argcnt, char *argvec[]);

#endif // _FSSHELL_H
