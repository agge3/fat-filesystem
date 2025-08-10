/**************************************************************
* GitHub-Name:: code-Wolfe, cheeto2003, agge3, kpowkitty
* Project:: Basic File System
*
* File:: macros.h
*
* Description:: Utility macros for calculations and error
* handling.
*
**************************************************************/

#ifndef _MACROS_H
#define _MACROS_H

#include "mydirent.h"
#include "types.h"
#include "vcb.h"

#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <syslog.h>

// CREDIT: http://www.maverick-os.dk/FileSystemFormats/FAT16_FileSystem.html

/**
 * The start of our reserved section (only includes the VCB right now, but we
 * can hold more in reserved by marking a reserved section). Also accounts for
 * if there are sectors before our partition for LBA. We call these "hidden" and
 * add our VOLUME_START for where to start reserved. In the simple case, this
 * resolves down to zero, but allows for expanding in complex cases.
 */
#define RESERVED_START(vcb) ((vcb)->hidden + VOLUME_START)

/**
 * The size of reserve section. In the simple case is one and includes only the
 * VCB.
 */
#define RESERVED_SIZE(vcb) ((vcb)->reserved_sectors)

/**
 * The start of the FAT; starts after reserved. In the simple case the FAT
 * starts right after the VCB, so this resolves to one.
 */
#define FAT_START(vcb) (RESERVED_START(vcb) + (vcb)->reserved_sectors)

/**
 * The size of FAT in sectors.
 *
 * @pre VCB is not NULL.
 *
 * @note Everything after the FAT will now be in clusters. We initialize the FAT
 * as sectors so it knows its exact size (behind the cluster abstraction).
 */
#define FAT_SIZE(vcb) ((vcb)->fatnum * (vcb)->sectors_per_fat)

// XXX DEPR. Same as ROOT_CLUSTER. Let's decide what we use more and stick to
// it.
#define ROOT_START(vcb)                                                        \
	(FAT_START(vcb) + ((vcb)->fatnum * (vcb)->sectors_per_fat))

/**
 * The starting cluster of rootfs. Casts to type WORD for cluster API.
 *
 * @pre VCB is not NULL.
 *
 * @code
 * VCB:		fat[0]
 * FAT:		fat[1..vcb->fatnum * vcb->sectors_per_fat]
 * ROOTFS:	fat[..+1]
 *
 * +1 for VCB and EOF
 * +vcb->fatnum for each FAT EOF
 * +(vcb->fatnum * vcb->sectors_per_fat) for each sector of the FAT(s)
 * @endcode
 */
#define ROOT_CLUSTER(vcb)                                                      \
	((WORD)(FAT_START(vcb) + ((vcb)->fatnum * (vcb)->sectors_per_fat)))

/**
 * The size of rootfs in clusters. Casts to type WORD for cluster API.
 *
 * @pre VCB is not NULL.
 *
 * @warning UNSAFE DOWNCAST, so ensure VCB is initialized safely to the API's
 * types.
 */
#define ROOT_SIZE(vcb)                                                         \
	((WORD)(((vcb)->rootdirs * sizeof(DIRENT)) / (vcb)->bytes_per_sector /     \
			(vcb)->sectors_per_cluster))

// XXX DEPR. Since everything is stored in FAT, we don't need. Also, rootfs can
// extend, breaking this.
#define DATA_START(vcb)                                                        \
	(ROOT_START(vcb) + (((vcb)->rootdirs * sizeof(DIRENT))) / \
	 (vcb)->bytes_per_sector))

// XXX DEPR. Since everything is stored in FAT, we don't need. Also, rootfs can
// extend, breaking this.
#define DATA_SIZE(vcb)                                                         \
	(((vcb)->total_clusters * (vcb)->sectors_per_cluster) -                    \
	 (RESERVED_SIZE(vcb) + FAT_SIZE(vcb) + ROOT_SIZE(vcb)))

/**
 * @note Except for rootfs (rootfs has a larger predefined size to avoid
 * resizing rootfs), we initialize a directory's directory entry list to the
 * size of an entire cluster. If it needs to expand later, then we can handle
 * that in the mkdir routine.
 */
#define DIRENT_PER_CLUSTER(vcb)                                                \
	(((vcb)->bytes_per_sector * (vcb)->sectors_per_cluster) / sizeof(DIRENT))

/**
 * @note To be used as the size of a new directory entry (in BYTEs) for it to
 * fill an entire cluster.
 */
#define CLUSTER_SIZE(vcb) ((vcb)->sectors_per_cluster * (vcb)->bytes_per_sector)

/**
 * Calculates a Chunk's default size in clusters from a Chunk size in bytes.
 * clusters = (bytes + cluster_size - 1) / cluster_size
 */
#define CHUNK_CLUSTERS(vcb, bytes)                                             \
	(((bytes) + CLUSTER_SIZE((vcb)) - 1) / CLUSTER_SIZE(vcb))

/**
 * Calculates number of clusters from bytes.
 * clusters = (bytes + cluster_size - 1) / cluster_size
 */
#define BYTES_TO_CLUSTERS(vcb, bytes)                                          \
	(((bytes) + CLUSTER_SIZE((vcb)) - 1) / CLUSTER_SIZE(vcb))

/**
 * Rounds bytes up to the amount of bytes that fill the required clusters for
 * bytes.
 */
#define BYTES_TO_CLUSTER_BYTES(vcb, bytes)                                     \
	(BYTES_TO_CLUSTERS((vcb), (bytes)) * CLUSTER_SIZE((vcb)))

/**
 * Dynamically calculate the size a new directory should be. Guarantees
 * that a directory will have the minimum disk space it needs, and not need to
 * be immediately extended.
 */
#define NEW_DIRENT_SIZE(vcb) ((CREATEDIR_SIZE + 1) * sizeof(DIRENT))

/**
 * Returns code and prints msg to syslog(2) with log level LOG_WARNING. Same
 * functionality as ERR and INFO, but instead it provides WARNING as the
 * context. It still returns out the same as the other two, therefore, it is
 * meant to be used to provide different context (i.e. WARN instead of INFO).
 */
#define WARN(code, msg)                                                        \
	do {                                                                       \
		syslog(LOG_WARNING, "%s", (msg));                                      \
		return (code);                                                         \
	} while (0)

/**
 * Returns code and prints msg to syslog(2) with log level LOG_ERR. In
 * production, we do not want debug messages printed to stdout. So, to provide
 * useful information on ERR while avoiding stdout, we provide this function.
 * It instead prints the message to /var/log/syslog. This is used in any
 * function that returns an error code or NULL, and particularly used to
 * report ERRORS. We have other similar functions: see INFO and WARN.
 */
#define ERR(code, msg)                                                         \
	do {                                                                       \
		syslog(LOG_ERR, "%s", (msg));                                          \
		return (code);                                                         \
	} while (0)

/**
 * Returns code and prints msg to syslog(2) with log level LOG_INFO. Same as
 * ERR(code, msg), but instead it is meant to be an INFORMATIONAL signal to the
 * user. It still errors out the same, but provides different context.
 */
#define INFO(code, msg)                                                        \
	do {                                                                       \
		syslog(LOG_INFO, "%s", (msg));                                         \
		return (code);                                                         \
	} while (0)

/**
 * Debug print. nop if DEBUG is turned off. Prints the file, line, and function
 * associated with where the DPRINT was called in. Includes a user specified
 * message optionally.
 *
 * Thanks to this thread for giving inspiration on file, line, and function.
 * @credit
 * https://stackoverflow.com/questions/1644868/define-macro-for-debug-printing-in-c
 */
#ifdef DEBUG
#define DPRINT(fmt, ...)                                                       \
	do {                                                                       \
		fprintf(stderr, "[DEBUG] %s:%d: %s: " fmt "\n", __FILE__, __LINE__,    \
				__func__, ##__VA_ARGS__);                                      \
	} while (0)
#else
#define DPRINT(fmt, ...) ((void)0)
#endif

/**
 * Same as DPRINT, but for TEST mode.
 */
#ifdef DEBUG
#define TPRINT(fmt, ...)                                                       \
	do {                                                                       \
		fprintf(stderr, "[TEST] %s:%d: %s: " fmt "\n", __FILE__, __LINE__,     \
				__func__, ##__VA_ARGS__);                                      \
	} while (0)
#else
#define TPRINT(fmt, ...) ((void)0)
#endif

/**
 * Dumps the bytes ptr points to as memory dump of the pointer. For debugging
 * memory dumps and comparing with hexdumps of disk.
 */
#ifdef DEBUG
#define DDUMP(ptr, size, name)                                                 \
	do {                                                                       \
		fprintf(stderr, "[DEBUG] %s:%d: %s: %s DUMP:\n", __FILE__, __LINE__,   \
				__func__, (name));                                             \
                                                                               \
		size_t dd_sz = (size_t)(size);                                         \
		BYTE *dump_buf = (BYTE *)(ptr);                                        \
                                                                               \
		for (size_t dd_i = 0; dd_i < dd_sz; dd_i += 16) {                      \
			fprintf(stderr, "%04zx: ", dd_i);                                  \
                                                                               \
			for (size_t dd_j = 0; dd_j < 16; ++dd_j) {                         \
				if (dd_j == 8) {                                               \
					fprintf(stderr, " ");                                      \
				}                                                              \
				if (dd_i + dd_j < dd_sz) {                                     \
					fprintf(stderr, "%02x ", dump_buf[dd_i + dd_j]);           \
				} else {                                                       \
					fprintf(stderr, "   ");                                    \
				}                                                              \
			}                                                                  \
                                                                               \
			fprintf(stderr, "\n");                                             \
		}                                                                      \
	} while (0)
#else
#define DDUMP(ptr, size, name) ((void)0)
#endif

/**
 * Debug tool to scan the FAT for any reserved clusters that have not been
 * marked as used (they should be immediately marked as used after allocation),
 * and prints the metadata associated with the call.
 */
#ifdef DEBUG
#define DRESERVED(vcb, fat)                                                    \
	do {                                                                       \
		int end =                                                              \
			((vcb)->sectors_per_fat * (vcb)->bytes_per_sector) / sizeof(FAT);  \
		DPRINT("end: %d.", end);                                               \
		DPRINT("fat address: %p", fat);                                        \
		for (int i = 0; i < end; i++) {                                        \
			if (fat[i] == RESERVED_CLUSTER) {                                  \
				fprintf(stderr,                                                \
						"[DEBUG] %s:%d: %s: Found RESERVED_CLUSTER: %d\n",     \
						__FILE__, __LINE__, __func__, i);                      \
			}                                                                  \
		}                                                                      \
	} while (0)
#else
#define DRESERVED(vcb, fat) ((void)0)
#endif

/**
 * Debug tool to print the currently assigned flags of a directory entry in
 * human-readable format. For use in debugging b_io with file flags.
 */
#ifdef DEBUG
#define DFLAGS(flags)                                                          \
	do {                                                                       \
		fprintf(stderr, "[DEBUG] %s:%d: %s: Flags (raw): %u (0x%08x)\n",       \
				__FILE__, __LINE__, __func__, (flags), (flags));               \
		if ((flags) & O_RDWR) {                                                \
			fprintf(stderr, "[DEBUG]\t\tO_RDWR\n");                            \
		}                                                                      \
		if ((flags) & O_WRONLY) {                                              \
			fprintf(stderr, "[DEBUG]\t\tO_WRONLY\n");                          \
		}                                                                      \
		if ((flags) & O_RDONLY) {                                              \
			fprintf(stderr, "[DEBUG]\t\tO_RDONLY\n");                          \
		}                                                                      \
		if ((flags) & O_CREAT) {                                               \
			fprintf(stderr, "[DEBUG]\t\tO_CREAT\n");                           \
		}                                                                      \
		if ((flags) & O_APPEND) {                                              \
			fprintf(stderr, "[DEBUG]\t\tO_APPEND\n");                          \
		}                                                                      \
	} while (0)
#else
#define DFLAGS(flag) ((void)0)
#endif

#endif // _MACROS_H
