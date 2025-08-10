/**************************************************************
* GitHub-Name:: code-Wolfe, cheeto2003, agge3, kpowkitty
* Project:: Basic File System
*
* File:: path.h
*
* Description:: Interface for filesystem path operations. Examples: Parsing and
* returning a data structure our filesystem understands (not a string path), and
* handling loading/finding directory entries in the path.
*
**************************************************************/

#ifndef _PATH_H
#define _PATH_H

#include "api.h"
#include "mydirent.h"
#include "types.h"
#include "fat.h"
#include <stdlib.h>

/**
 * @struct PathInfo
 * Structure to hold results of path parse.
 *
 * @var DIRENT *parent_dir	A pointer to the parent directory. CAN be rootfs or
 * 							cwd, so make sure not to free global pointers!
 *
 * @var int index			The index of the found element (last_element) in the
 * 							parent's directory vector. <0 indicates an error
 * 							finding (see error codes of parse_path).
 *
 * @var char *last_element	The name of the last element from parse_path. DOES
 * 							NOT load this last element into memory because it
 * 							may not exist (and sometimes is expected not to
 * 							exist). The purpose of last_element is to provide
 * 							our caller the parent directory vector and whatever
 * 							last_element information that need to perform their
 * 							operation from parent.
 **/
typedef struct PathInfo {
	DIRENT *parent_dir;
	int index;

	// xxx let's make const, this should never be changed and we're being
	// declarative that it should never be changed.
	char *last_element;
} PathInfo;

/**
 * Parses a file path into its parent directory and last element.
 *
 * This function converts a pathname string into a PathInfo object that contains
 * the parent directory, the name of the last element in the path, and the index
 * of this element within its parent directory. It handles both absolute paths
 * (starting with "/") and relative paths (relative to the current working
 * directory).
 *
 * The function traverses the path component by component, loading directories
 * as needed using load_directory(), and finding each component using
 * find_in_directory(). For each component except the last, it verifies that the
 * component is a directory. The last component may be either a file or
 * directory, or may not exist at all.
 *
 * @pre The global pointers rootfs and cwd must be initialized before calling
 * this function.
 * @pre The function assumes that the VCB is properly initialized.
 * @pre The pathname should be a valid C string.
 *
 * @post If successful, the returned PathInfo will contain a parent_dir pointer
 * (which may be either rootfs or a newly allocated directory vector), the name
 * of the last path component as last_element, and the index of this component
 * in parent_dir.
 * @post If the path doesn't exist, last_element will contain the name of the
 * non-existent component, and index will be MFS_NOT_FOUND.
 * @post The caller is responsible for freeing the returned PathInfo using
 * destroy_path_info().
 *
 * @param const char *path   The pathname to parse. May be absolute (starting
 * with "/") or relative to the current working directory.
 *
 * @param PathInfo *path_info Pointer to a PathInfo structure to be filled with
 * the parse results. This must be a pre-allocated structure.
 *
 * @return Returns MFS_SUCCESS if path was found. Returns MFS_FAILURE on
 * general error. Returns MFS_NOT_FOUND if a path component is not found.
 * Returns MFS_NOT_DIR when it reaches a file, and thus cannot continue
 * searching.
 */
int parse_path(const char *path, PathInfo *path_info);

/* HELPER FUNCTIONS */

/**
 * Searches for a directory entry in a directory vector by matching
 * start_cluster.
 *
 * This function iterates through a directory vector to find a directory entry
 * with a matching start_cluster value. It continues searching until it either
 * finds a match or encounters the DIR_TERMINATE marker that indicates the end
 * of the directory.
 *
 * @pre The dir parameter must not be NULL and must point to a valid directory
 * vector.
 * @pre The de parameter must represent a valid directory entry with a valid
 * start_cluster.
 *
 * @post If no matching entry is found, MFS_NOT_FOUND is returned.
 *
 * @param DIRENT *dir        Pointer to the directory vector to search within.
 * @param DIRENT de          The directory entry to search for (matching is done
 * based on the start_cluster field).
 *
 * @return int               The index of the matching directory entry in the
 * directory vector if found, or MFS_NOT_FOUND if no match is found.
 */
int find_de(DIRENT *dir, DIRENT de);

/**
 * Searches for a directory entry in a directory vector by name.
 *
 * This function iterates through a directory vector to find a directory entry
 * with a matching filename. It continues searching until it either finds a
 * match or encounters the DIR_TERMINATE marker that indicates the end of the
 * directory.
 *
 * @pre The dir parameter must not be NULL and must point to a valid directory
 * vector.
 * @pre The name parameter must not be NULL and must be a valid null-terminated
 * string.
 *
 * @post The function does not modify the directory vector or any entries.
 * @post If no matching entry is found, MFS_NOT_FOUND is returned.
 *
 * @param DIRENT *dir        Pointer to the directory vector to search within.
 * @param const char *name   The name of the directory entry to search for.
 *
 * @return int               The index of the matching directory entry in the
 * directory vector if found, or MFS_NOT_FOUND if no match is found. Returns
 * MFS_FAILURE if either parameter is NULL.
 */
int find_in_directory(DIRENT *dir, const char *name);

/**
 * Loads a directory's contents from disk into memory.
 *
 * This function reads a directory's entries from disk into a dynamically
 * allocated memory buffer. It takes a directory entry structure, verifies that
 * it represents a directory, allocates sufficient memory based on the
 * directory's filesize, and then uses read_data() to load the actual directory
 * contents from the appropriate clusters on disk.
 *
 * @pre The dir_entry parameter must not be NULL and must represent a valid
 * directory (with the DIR_ATTR bit set in its attr field).
 * @pre The dir_entry must have a valid start_cluster and filesize that
 * correctly reflect the directory's location and size on disk.
 * @pre The global VCB (vcb) must be properly initialized.
 *
 * @post If successful, a new memory buffer containing the directory entries is
 *       allocated and returned. This buffer must be freed by the caller using
 *       destroy_dirvec() when no longer needed.
 * @post If unsuccessful (e.g., if dir_entry is NULL, not a directory, or
 * read_data fails), NULL is returned and no memory is allocated.
 *
 * @param DIRENT *dir_entry  Pointer to the directory entry structure
 * representing the directory to be loaded.
 *
 * @return DIRENT*           Pointer to the newly allocated buffer containing
 * the directory entries if successful, or NULL if an error occurred.
 */
DIRENT *load_directory(DIRENT *dir_entry);

/**
 * Determines whether a directory entry represents a directory or a file.
 *
 * This function examines the attribute byte of a directory entry to check if
 * the DIR_ATTR bit is set, which indicates that the entry represents a
 * directory rather than a regular file.
 *
 * @pre The directory entry structure should be properly initialized if not
 * NULL.
 *
 * @post The function does not modify the directory entry.
 *
 * @param DIRENT *dir_entry  Pointer to the directory entry structure to check.
 *                           Can be NULL, in which case the function returns 0.
 *
 * @return int               Returns 1 (true) if the entry is a directory,
 *                           or 0 (false) if the entry is a file or NULL.
 */
int is_directory(DIRENT *dir_entry);

/**
 * Destructor for created PathInfo. PathInfo is the owner of it's parent_dir
 * pointer and will destroy accordingly. We also guard against freeing rootfs
 * and cwd in this routine.
 *
 * @pre Nothing. The PathInfo may either be valid or not valid, and we'll guard
 * accordingly.
 *
 * @post PathInfo is freed and its pointer is NULL.
 *
 * @param PathInfo **path_info	The Chunk to be destroyed. We pass an address to
 * 								the pointer because we'll NULL the pointer too.
 *
 * @return int 					MFS_SUCCESS on success; MFS_FAILURE and the
 * 								failure printed to log on failure.
 */
int destroy_path_info(PathInfo **path_info);

#endif
