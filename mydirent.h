/**************************************************************
* GitHub-Name:: code-Wolfe, cheeto2003, agge3, kpowkitty
* Project:: Basic File System
*
* File:: dirent.h
*
* Description:: Directory entry structure definition.
*
**************************************************************/

#ifndef _MYDIRENT_H
#define _MYDIRENT_H

#include "types.h"

/**
 * @struct DIRENT
 * A structure for holding a given file/directory's meta data.
 */
typedef struct DIRENT {
	/**
	 * The actual name of the file.
	 */
	BYTE filename[FILENAME_SIZE]; // 128 bytes

	/**
	 * The files permissions.
	 */
	DWORD mode; // 4 bytes

	/**
	 * The user id of the file.
	 */
	DWORD uid; // 4 bytes

	/**
	 * The group id of the file.
	 */
	DWORD gid; // 4 bytes

	/**
	 * How the file should be handled, i.e. O_RDONLY.
	 */
	DWORD flags; // 4 bytes

	/**
	 * 0x4 for DIR or 0x0 for FILE.
	 */
	BYTE attr; // 1 byte

	/**
	 * Creation time.
	 */
	WORD ctime; // 2 bytes

	/**
	 * Creation date.
	 */
	WORD cdate; // 2 bytes

	/**
	 * Access time.
	 */
	WORD atime; // 2 bytes

	/**
	 * Access date.
	 */
	WORD adate; // 2 bytes

	/**
	 * Write time.
	 */
	WORD wtime; // 2 bytes

	/**
	 * Write date.
	 */
	WORD wdate; // 2 bytes

	/**
	 * The starting cluster on disk of this file.
	 */
	WORD start_cluster; // 2 bytes

	/**
	 * The amount of USED directories, not including DIR_TERMINATE or
	 * DIR_UNUSED.
	 */
	WORD reclen; // 2 bytes

	/**
	 * The amount of space this file takes up on disk.
	 */
	DWORD filesize; // 4 bytes
} __attribute__((packed)) DIRENT;

/**
 * @note FAT doesn't need a freespace bitmap. We scan the entire fat table to
 * check how much is unallocated.
 */

#endif // _MYDIRENT_H
