/**************************************************************
* GitHub-Name:: code-Wolfe, cheeto2003, agge3, kpowkitty
* Project:: Basic File System
*
* File:: api.h
*
* Description:: Interface for file system API functions.
*
**************************************************************/

#ifndef _API_H
#define _API_H

#include "fat.h"
#include "mydirent.h"
#include "types.h"
#include "vcb.h"

/**
 * @struct Context
 * Context struct for traverse_fat callback. Context will always contain a
 * pointer to the VCB, the cluster of the operation, and a void * of operation
 * data (which the operation should know how to extract).
 */
typedef struct Context {
	/**
	 * The cluster of the current operation.
	 */
	WORD cluster;

	/**
	 * For the operation to extract information from.
	 */
	void *data;

	/**
	 * The strategy pattern, i.e. size of clusters to be read, or INVALID_WORD
	 * for counting amount of clusters on disk.
	 */
	WORD clusters;
} Context;

/* Function declarations */

/**
 * Iterator for FAT clusters.
 *
 * This function retrieves the next cluster in a File Allocation Table (FAT)
 * chain given the current cluster number. It accesses the global FAT array to
 * find the value stored at the current cluster index, which points to the next
 * cluster in the chain. The function includes error checking for various
 * special cluster values such as FREE_CLUSTER, BAD_SECTOR, and END_OF_FILE
 * markers.
 *
 * @pre The global FAT must be initialized before calling this function.
 * @pre The current cluster must not be FREE_CLUSTER, BAD_SECTOR, or greater
 * than or equal to END_OF_FILE. These values would trigger warning messages.
 *
 * @param WORD current    The current cluster number used as an index into the
 * FAT.
 *
 * @return WORD           The next cluster number in the FAT chain, or
 * INVALID_WORD if an error occurs.
 *
 * @warning This function will log warnings if called with invalid cluster
 * values.
 */
WORD next_cluster(WORD current);

/**
 * Provides a callback to traverse the FAT table from a start cluster (in
 * Context).
 *
 * This function traverses the File Allocation Table (FAT) from a starting
 * cluster to the ending cluster, applying a callback function at each step.
 * This abstraction allows complex operations to be performed on each cluster
 * while keeping the traversal logic centralized in one place.
 *
 * @pre The global FAT must be initialized before calling this function.
 * @pre The starting cluster in ctx must not be INVALID_WORD, FREE_CLUSTER,
 *      RESERVED_CLUSTER, BAD_SECTOR, or greater than or equal to END_OF_FILE.
 * @pre If a callback function f is provided, it must handle the Context
 * structure appropriately.
 *
 * @param int (*f)(Context *)  Optional callback function executed at each valid
 * cluster. If NULL, this function simply counts clusters or finds the end
 *                             cluster.
 *
 * @param Context *ctx         Pointer to a Context structure containing:
 *                             - cluster: The current cluster being processed
 *                             - data: Generic pointer usable by the callback
 * (e.g., buffer for read/write operations, data for printing, etc.)
 *                             - clusters: Maximum number of clusters to
 * traverse
 *
 * @return int                 A count of how many clusters have been traversed
 * (always at least one if a valid start cluster was provided), or a negative
 *                             value if an error occurred or if a callback
 * returns a negative value.
 *
 * @post                       The ctx->cluster field will be updated to point
 * to the last cluster in the chain that was successfully traversed. Count is
 * incremented AFTER determining a cluster is not reserved, as reserved clusters
 * are end-of-chain markers, not actual clusters. Postfix on count is used to
 * ensure inclusive counting.
 */
int traverse_fat(int (*f)(Context *), Context *ctx);

/**
 * High-level logical filesystem wrapper for low-level read. Converts clusters
 * to actual blocks.
 *
 * This function provides an abstraction layer between the filesystem's logical
 * addressing (clusters) and the physical storage's addressing (blocks/LBA). It
 * reads a specified cluster from disk into a provided buffer, handling the
 * conversion from cluster number to LBA position based on the filesystem's
 * Volume Control Block (VCB) parameters.
 *
 * @pre The global VCB (vcb) must be initialized before calling this function.
 * @pre The cluster parameter must not be FREE_CLUSTER, BAD_SECTOR, or greater
 * than or equal to END_OF_FILE, as these are special markers in the FAT.
 * @pre The buf parameter must not be NULL and must point to allocated memory
 *      sufficient to hold a full cluster of data.
 *
 * @param WORD cluster    The logical cluster number to read from disk.
 * @param void *buf       The buffer to read the cluster data into. Must be at
 * least vcb->sectors_per_cluster * vcb->bytes_per_sector bytes in size.
 *
 * @return int            MFS_SUCCESS if the read was successful, or
 *                        MFS_FAILURE with an error message if an error
 * occurred.
 *
 *
 * @note The function translates between the filesystem's cluster addressing and
 * the low-level block addressing by calculating the LBA position as: lba_pos =
 * RESERVED_START(vcb) + cluster This allows the FAT to be the source of truth
 * for the filesystem's logical organization, while handling the physical access
 * details internally.
 */
int read_cluster(WORD cluster, void *buf);

/**
 * High-level logical filesystem wrapper for low-level write. Converts clusters
 * to actual blocks.
 *
 * This function provides an abstraction layer between the filesystem's logical
 * addressing (clusters) and the physical storage's addressing (blocks/LBA). It
 * writes data from a provided buffer to a specified cluster on disk, handling
 * the conversion from cluster number to LBA position based on the filesystem's
 * Volume Control Block (VCB) parameters.
 *
 * @pre The global VCB (vcb) must be initialized before calling this function.
 * The cluster parameter must not be BAD_SECTOR or greater than or equal to
 * END_OF_FILE, as these are special markers in the FAT. The buf parameter must
 * not be NULL and must point to valid data to be written.
 *
 * @param WORD cluster    The logical cluster number to write to on disk.
 *
 * @param void *buf       The buffer containing data to write to the cluster.
 *
 * @return MFS_SUCCESS if the write was successful, or MFS_FAILURE with an
 * error message if an error occurred.
 *
 * @note void *buf must contain at least vcb->sectors_per_cluster *
 * vcb->bytes_per_sector bytes of valid data.
 *
 * @warning This function will log warnings or errors if called with invalid
 * parameters or if the underlying LBAwrite operation fails.
 *
 * @note The function translates between the filesystem's cluster addressing and
 * the low-level block addressing by calculating the LBA position as: lba_pos =
 * RESERVED_START(vcb) + cluster This allows the FAT to remain the source of
 * truth for the filesystem's logical organization, while the physical access
 * details are handled internally.
 */
int write_cluster(WORD cluster, void *buf);

/**
 * Factory method for creating a directory entry. Handles the instantiation
 * procedure of a DIRENT struct and returns the instantiated struct.
 *
 * @note A shallow copy is fine - there's no pointer types and the struct is
 * intended to be immediately assigned as an element in a directory vector.
 *
 * @pre Callers are expected to DOWNCAST MFS's API types, but the POSIX
 * types are downcasted internally so they can be passed directly.
 *
 * @param const char *name	The name of this directory entry. Will be
 * 							zero-padded to fill FILENAME_SIZE.
 *
 * @param mode_t mode		POSIX mode_t for permissions.
 *
 * @param WORD cluster		The start cluster of this directory entry.
 *
 * @param uid_t uid			POSIX uid_t for user ID.
 *
 * @param gid_t gid			POSIX gid_t for group ID.
 *
 * @param BYTE attr			The attribute BYTE on whether this is a directory or
 * a file.
 *
 * @param WORD reclen		The record length of this directory entry. Either
 * 							CREATEDIR_SIZE if this directory entry is part of a
 * 							larger creation routine (e.g., createdir), or
 * 							INVALID_WORD for file.
 *
 * @param DWORD filesize	The size of this directory on disk. Must be a valid
 * 							DWORD (i.e., not MAX_DWORD or INVALID_WORD) - that
 * 							is the largest filesize MFS supports.
 *
 * @return DIRENT			An instantiated DIRENT struct.
 */
DIRENT mkdirent(const char *name, WORD cluster, mode_t mode, uid_t uid,
				gid_t gid, BYTE attr, WORD reclen, DWORD filesize);

/**
 * Factory method for creating a directory. Initializes self (dot) and parent
 * (dot dot) entries and terminates the directory. We now call this our
 * directory vector and return a pointer to the vector.
 *
 * @remark This method is effectively a wrapper for mkdirent that forwards its
 * parameters to create self and extracts parent's self to create parent. Pass
 * NULL as parent to create rootfs (root has no parent). rootfs' self and parent
 * entries will be the same, except for being named dot and dot dot,
 * respectively.
 *
 * @pre freespace must be called to allocate a start cluster for this
 * directory vector, or else there will be no place in the FAT to write this
 * directory.
 *
 * @post Caller is responsible for writing and freeing the created directory
 * vector.
 *
 * @param Context *ctx		Context containing the start cluster as cluster,
 * 							name as data, and INVALID_WORD for the entire FAT
 * 							chain.
 *
 * @param DIRENT *parent	The parent's directory vector (to index parent's
 * 							self). Can be NULL for rootfs as stated in remarks.
 *
 * @param mode_t mode		POSIX mode_t for permissions.
 *
 * @param uid_t uid			POSIX uid_t for user ID.
 *
 * @param gid_t gid			POSIX gid_t for group ID.
 *
 * @param ull_t size		The size on disk - obtained from freespace Chunk
 * 							that was allocated for this directory.
 *
 * @return DIRENT*			A vector of directory entries held in memory,
 * 							terminated by DIR_TERMINATE as the first byte of the
 * 							last directory entry.
 */
DIRENT *createdir(Context *ctx, DIRENT *parent, mode_t mode, uid_t uid,
				  gid_t gid, ull_t size);

/**
 * Deallocates memory for a directory vector and nullifies its pointer.
 *
 * This function safely destroys a directory vector by freeing its allocated
 * memory and setting the pointer to NULL to prevent dangling pointer issues.
 * The function handles the case where the input pointers are already NULL,
 * allowing it to be safely called multiple times on the same pointer or on
 * uninitialized pointers.
 *
 * @pre Caller must pass the address of the pointer to allow nullification. The
 * pointer may already be NULL, which is handled gracefully with an early
 * return.
 *
 * @post If the input was valid, the directory vector is freed and the pointer
 * is set to NULL. If the input was already NULL, the function returns
 * successfully without any operations.
 *
 * @param DIRENT **dirvec   Pointer to a pointer to the directory vector to be
 * freed. The double pointer allows the function to nullify the caller's pointer
 * after freeing, preventing use-after-free errors.
 *
 * @return int              MFS_SUCCESS on successful deallocation or if dirvec
 * was already NULL
 */
int destroy_dirvec(DIRENT **dirvec);

#endif // _API_H
