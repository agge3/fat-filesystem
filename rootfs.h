/**************************************************************
* GitHub-Name:: code-Wolfe, cheeto2003, agge3, kpowkitty
* Project:: Basic File System
*
* File:: rootfs.h
*
* Description:: Interface for root filesystem operations.
*
**************************************************************/

#ifndef _ROOTFS_H
#define _ROOTFS_H

#include "api.h"
#include "macros.h"
#include "mydirent.h"
#include "types.h"
#include "vcb.h"

/* Function declarations */
/**
 * Takes context structure for the ROOTFS. It reads it cluster by cluster,
 * using read_cluster to do so.
 *
 * @param Context *ctx		The valid context structure containing the details
 * 							necessary to start reading ROOTFS.
 *
 * @return the amount of clusters read of ROOTFS.
 */
int read_rootfs(Context *ctx);

/**
 * To be called upon system shutdown (exitFileSystem()). ROOTFS is never
 * written except in that case. Uses write_data from the freespace manager to
 * handle writing its data.
 *
 * @return MFS_SUCCESS upon success or MFS_FAILURE on failure.
 */
int write_rootfs(void);

/**
 * Initializes current working directory. This is always intialized to root.
 * CWD is a global pointer. It is called at the end of init_rootfs, as it needs
 * root initialized first before it can be instantiated.
 *
 * @post this is a global pointer that should be handled with extreme care.
 *
 * @return MFS_SUCCESS upon success or MFS_FAILURE upon failure.
 */
int init_cwd(void);

/**
 * Initializes rootfs. This is always initialized at system startup. ROOTFS
 * is a global pointer. It also handles intializing CWD. It handles both
 * new ROOTFS instantiation and old ROOTFS retrieval.
 *
 * @post this is a global pointer that should be handled with extreme care.
 *
 * @return init_cwd, which subsequently returns MFS_SUCCESS upon success or
 * MFS_FAILURE upon failure.
 */
int init_rootfs(void);

/**
 * Destructor routine for rootfs. ONLY to be called at system shutdown/failure.
 * Handles destroying all in-memory parts of ROOTFS, and called at
 * exitFileSystem().
 *
 * @return MFS_SUCCESS upon success or MFS_FAILURE upon failure.
 */
int destroy_rootfs(void);

/**
 * When a directory needs to be extended, we have to reassign the pointer.
 * This causes subsequent stale memory references occasionally. This is a
 * helper routine to catch these stale memory references and reassign our
 * globals: ROOTFS and CWD.
 *
 * @param DIRENT **de		The valid directory to store the correct pointer
 * 							in. It reassigns it to ROOTFS or CWD depending
 * 							upon its start_cluster.
 *
 * @return MFS_SUCCESS upon success or MFS_FAILURE upon failure.
 */
int revalidate_globals(DIRENT **de);

/* Global root filesystem pointer */
extern DIRENT *rootfs;
extern DIRENT *cwd;
extern char *cwdstr;

#endif // _ROOTFS_H
