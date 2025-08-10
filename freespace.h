/**************************************************************
* GitHub-Name:: code-Wolfe, cheeto2003, agge3, kpowkitty
* Project:: Basic File System
*
* File:: freespace.h
*
* Description:: Definitions for freespace manager.
*
**************************************************************/

#ifndef _FREESPACE_H
#define _FREESPACE_H

#include "api.h"
#include "fat.h"
#include "macros.h"
#include "types.h"

#include "external/fsLow.h"

/**
 * @struct Context
 * ADT for freespace's allocation unit.
 */
typedef struct Chunk {
	/**
	 * An allocated byte buffer to write to.
	 */
	BYTE *buf;

	/**
	 * [PRIVATE] The clusters array the was allocated. Can be used
	 * to find the start cluster allocated.
	 */
	WORD *clusters;

	/**
	 * The size (in bytes) of the allocated Chunk; also the size of
	 * the buffer to write to. MAY be less than requested in
	 * free_commit, so correctness should be confirmed.
	 */
	DWORD size;
} Chunk;

/**
 * Helper function for read_data: reads a cluster from a given Context.
 *
 * @param		Context *ctx		The structure holding the cluster to be
 * 									read.
 *
 * @return		Success/Failure code.
 *
 * @warning Increments the data pointer in Context, so make sure to keep a copy
 * of the original pointer to not have an invalid pointer.
 */
int read_data_helper(Context *ctx);

/**
 * Creates a Context structure with the given parameters to prepare for reading
 * data with the FAT. To be used in combination with read_data_helper, which
 * handles the data structure.
 *
 * @param WORD start			The starting position to be read from.
 *
 * @param void *data			The data buffer to be read into.
 *
 * @param WORD clusters			A strategy for how to use this data (i.e.
 * 								amount of clusters, INVALID_WORD, etc.).
 *
 * @return The amount of clusters read into data, or a negative integer error
 * code.
 */
int read_data(WORD start, void *data, WORD clusters);

/**
 * Helper function for write_data. Like read_data_helper, it handles the void *
 * data structure. It increments the data pointer in Context.
 *
 * @warning Increments the data pointer in Context, so make sure to keep a copy
 * of the original pointer to not have an invalid pointer.
 *
 * @param Context *ctx		The associated context structure to the data
 * 							desired to be written to disk.
 *
 * @return the amount of clusters written, or a negative integer error code.
 */
int write_data_helper(Context *ctx);

/**
 * To be called when in-memory data needs to be written to disk. Commonly
 * called upon new file creation, removal, or if there are any updates. ROOTFS
 * and CWD are not written immediately -- they are both updated on disk when
 * the filesystem is closed.
 *
 * @pre The caller must valid that the start cluster, data, and clusters
 * strategy are what they want before calling this function.
 *
 * @post This function does not handle free'ing any memory, so if a directory
 * was previously loaded into memory before this, the caller is expected
 * to handle free'ing that still.
 *
 * @param WORD start		The validated start cluster
 *
 * @param void *data		The structure holding the information to be written
 * 							to disk.
 *
 * @param WORD clusters		INVALID_WORD to ensure traverse_fat never goes past
 * 							INVALID_WORD.
 *
 * @return	The amount of clusters read into data, or a negative integer error
 * code.
 */
int write_data(WORD start, void *data, WORD clusters);

/**
 * To be called when the caller needs to shrink the amount of clusters a file
 * is taking up on disk. Mainly called in dir_trim, where it handles the
 * shrinking of the allocated freespace the directory to be trimmed had.
 *
 * @pre The caller must validate the starting cluster and bytes before passing
 * it into this function, as this function does NOT validate that it is
 * actually shrinking the desired thing.
 *
 * @param WORD start		The desired starting cluster to be trimmed.
 *
 * @param DWORD bytes		The desired amount of bytes to be trimmed from
 * 							that series of clusters.
 *
 * @return the amount of clusters freed upon success, or MFS_FAILURE upon
 * failure.
 */
int free_shrink(WORD start, DWORD bytes);

/**
 * To be called when the caller needs to grow the amount of clusters for
 * a given structure on disk. This is typically called in dir_extend when it
 * has validated that a directory structure on disk has run out of room. Not
 * to be confused with in-memory extending, which is handled elsewhere.
 *
 * @pre The caller must valdiate the starting cluster and bytes to be grown
 * before passing it into this function, as this function does NOT validate
 * that it is actually growing the desired expectation.
 *
 * @param WORD start		The desired starting cluster to be grown from.
 *
 * @param DWORD bytes		The desired amount of bytes to be grown starting
 * 							from the passed in WORD start.
 *
 * @return the grown chunk upon success, or NULL upon failure.
 */
Chunk *free_grow(WORD start, DWORD bytes);

/**
 * Internal freespace helper to find num amount of FREE_CLUSTERs. Populates the
 * clusters array with the FREE_CLUSTERs.
 *
 * @pre Clusters array is at least size num.
 *
 * @post Caller confirms that they have all the clusters they requested.
 *
 * @param WORD *clusters	The clusters array to be populated.
 *
 * @param WORD num			The number of FREE_CLUSTERs to find.
 *
 * @return The number of FREE_CLUSTERs found, or <0 on error. Caller must
 * confirm not <0 and then DOWNCAST to their expected type (e.g., WORD).
 */
int find_clusters(WORD *clusters, WORD num);

/**
 * Destructor for allocated Chunk. free_commit also destroys the allocated Chunk
 * upon commit, but we provide a public destructor for the case where the caller
 * has an early failure exit before committing, has allocated their own Chunk
 * without using the freespace API (only rootfs should do this), or for internal
 * use in free_commit.
 *
 * @pre Nothing. The Chunk may either be valid or not valid, and we'll guard
 * accordingly.
 *
 * @post Chunk is freed and its pointer is NULL.
 *
 * @param Chunk **chunk			The Chunk to be destroyed. We pass an address
 * 								to the pointer because we'll NULL the pointer
 * 								too.
 *
 * @return MFS_SUCCESS on success; MFS_FAILURE and the failure printed to log on
 * failure.
 */
int destroy_chunk(Chunk **chunk);

/**
 * Freespace allocator for new disk space. We provide a Chunk with the metadata
 * and a buffer pointer the caller can either write to or reassign to point to
 * their own data. The caller may specify a size and NULL for freespace to use
 * their size, or NULL and a saveptr to have an increasing allocation unit with
 * each iterator call of saveptr (saveptr will store the current size).
 *
 * @post Caller is expected to confirm the Chunk's size matches their requested
 * size.
 *
 * @param ull_t *size		Caller's request size. Optional and should be NULL
 * if caller want's iterator saveptr.
 *
 * @param ull_t *saveptr	Stores the increasing allocation size if the caller
 * 							wants to use the iterator saveptr. Optional and NULL
 * 							if the caller supplies requested size.
 *
 * @return Chunk*			The allocated Chunk storing a buffer to write to,
 * 							the array of clusters that were allocated (indices),
 * 							and the size that was allocated.
 */
Chunk *free_alloc(ull_t *size, ull_t *saveptr);

/**
 * To be called when writing a chunk to the disk. Handles the low-level API call
 * LBAwrite.
 *
 * @pre Does not validate that it's the chunk the caller wants written, simply
 * makes sure it is A valid chunk. So, the caller is expected to make sure
 * it's the chunk they want written.
 *
 * @param Chunk *chunk		The validated chunk to be written to.
 *
 * @return MFS_SUCCESS on success, or MFS_FAILURE on failure.
 */
int write_chunk(Chunk *chunk);

/**
 * Commits an allocated chunk to disk and frees the Chunk.
 *
 * @pre The Chunk must be valid and allocated by free_alloc to confirm validity.
 * There is a special exception that rootfs may allocate its own Chunk, since it
 * knows where it must be stored.
 *
 * @post Chunk is written to freespace and to disk. Chunk is freed and its
 * pointer is NULL.
 *
 * @return MFS_SUCCESS on success; MFS_FAILURE and the failure printed to log on
 * failure.
 */
int free_commit(Chunk **chunk);

/**
 * Internal iterator to find the next free cluster in the FAT.
 *
 * @post Marks the free cluster found as RESERVED_CLUSTER. Will need to be
 * unmarked when written to using Chunk's clusters array. Caller must DOWNCAST
 * int to the correct type (usually WORD) and handle <0 error codes.
 *
 * @warning Dangerous to use outside of freespace's internal use and could
 * corrupt the FAT if used by unprivileged accessors to the FAT. The caller
 * should have ownership/modification privilege to the FAT (i.e., ONLY VCB, FAT,
 * rootfs, and freespace).
 *
 * @return The next valid cluster in the FAT, END_OF_FILE if there is none, or
 * MFS_FAILURE and the failure printed to log on failure.
 */
int free_next();

/**
 * Internal callback function for traverse_fat in free_release. Takes a Context
 * to peform the release operation in each traversal callback.
 *
 * @param Context *ctx	A valid Context requiring only cluster to perform the
 * release on.
 *
 * @return MFS_SUCCESS on success.
 *
 * @note Currently no failure condition, so no failure code. API may change to
 * MFS_FAILURE on failure, so guard accordingly.
 */
int free_release_function(Context *ctx);

/**
 * Release an allocated region of disk space. Marks the region as FREE_CLUSTER.
 * FREE_CLUSTER means the cluster is now able to be allocated again; data on
 * disk doesn't matter, because we always funnel through our freespace lookup
 * table to determine available data on disk.
 *
 * @pre cluster is the start cluster in a FAT chain. Frees the entire FAT chain.
 *
 * @post Caller checks if the return is MFS_SUCCESS, <0 (error), or >0 (amount
 * of clusters freed in a traversal failure).
 *
 * @note This is a FAT-based implementation. We always free the entire FAT chain
 * from the starting cluster here. If used recklessly, and cluster is not the
 * start cluster, we can have a corrupted FAT state.
 *
 * @param WORD cluster	The start cluster of the chain to be freed.
 *
 * @return int	MFS_SUCCESS on success, the amount of clusters freed if
 * traversal fails at any point, or MFS_FAILURE and the failure printed to log
 * on failure.
 */
int free_release(WORD cluster);

#endif // _FREESPACE_H
