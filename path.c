/**************************************************************
* GitHub-Name:: code-Wolfe, cheeto2003, agge3, kpowkitty
* Project:: Basic File System
*
* File:: path.c
*
* Description::
*
**************************************************************/

#include "path.h"
#include "api.h"
#include "freespace.h"
#include "macros.h"
#include "rootfs.h"
#include "types.h"

#include <alloca.h>
#include <stdlib.h>
#include <string.h>

// checking if a directory entry represents a directory
// param dir_entry: pointer to the dir entry to test
// return non zero: if entry has the dir_attr bit set...
// zero otherwise or if dir_entry is null
int is_directory(DIRENT *dir_entry) {
	if (dir_entry == NULL) {
		// NULL is not a directory
		return 0;
	}

	DPRINT("attr: %d", dir_entry->attr);
	DPRINT("DIR_ATTR: %d", DIR_ATTR);
	DPRINT("%d", dir_entry->attr & DIR_ATTR);
	return (dir_entry->attr & DIR_ATTR);
}

// find index of dir entry by matching its start cluster
// param dir: array of di entries to search
// param de: dor entry whose start cluster is used on search key
// return: index of matching entry or MFS_NOT_FOUND if not found
int find_de(DIRENT *dir, DIRENT de) {
	if (dir == NULL) {
		ERR(MFS_FAILURE, "dir was NULL.");
	}

#ifdef DEBUG
	if (dir == rootfs) {
		DPRINT("dir is rootfs");
	}
	if (dir == cwd) {
		DPRINT("dir is cwd");
	}
#endif

	int i = 0;
	while ((BYTE)(dir[i].filename[0]) != DIR_TERMINATE) {
		if ((BYTE)(dir[i].filename[0]) == DIR_UNUSED) {
			i++;
			continue;
		}

		if (dir[i].start_cluster == de.start_cluster) {
			DPRINT("Found start_cluster match: %d", de.start_cluster);
			return i;
		}
		i++;
	}

	DPRINT("start_cluster not found: %d", de.start_cluster);
	return MFS_NOT_FOUND; // not found
}

// find index of dir entry by filename
// param dir: array of di entry to search
// param name: null terminated string name to search for
// return index of matching entry: MFS_NOT_FOUND if not found
int find_in_directory(DIRENT *dir, const char *name) {
	if (dir == NULL) {
		DPRINT("dir was NULL.");
		ERR(MFS_FAILURE, "dir was NULL.");
	}

	if (name == NULL) {
		DPRINT("name was NULL.");
		ERR(MFS_FAILURE, "name was NULL.");
	}

#ifdef DEBUG
	if (dir == rootfs) {
		DPRINT("dir is rootfs");
	}
	if (dir == cwd) {
		DPRINT("dir is cwd");
	}
#endif

	DPRINT("Looking for filename: %s", name);

	int i = 0;
	while ((BYTE)(dir[i].filename[0]) != DIR_TERMINATE) {
		// XXX .. is not null terminated, so cannot be printed. FIX
		DPRINT("Current filename: %s", (char *)dir[i].filename);
		// skip unused entries
		if ((BYTE)(dir[i].filename[0]) == DIR_UNUSED) {
			i++;
			continue;
		}

		if (strcmp((char *)dir[i].filename, name) == 0) {
			DPRINT("Found filename match: %s", (char *)dir[i].filename);
			return i;
		}
		i++;
	}

	DPRINT("Filename not found: %s", name);
	return MFS_NOT_FOUND; // not found
}

// load on disk direcotry into memory
// read cluster data,allocates buff,retrieves all dir entryies
// param dir_entry: pointer to a dir entry whose start_cluster will be used
// return pointer to newly allocated array of DIRENT entries... or NULL on fail
DIRENT *load_directory(DIRENT *dir_entry) {

	DPRINT("ENTER");

	if (dir_entry == NULL) {
		DPRINT("dir_entry is NULL");
		return NULL;
	}
	if (!is_directory(dir_entry)) {
		DPRINT("dir_entry is not a directory");
		return NULL;
	}

#ifdef DEBUG
	if (dir_entry == rootfs) {
		DPRINT("dir_entry is rootfs");
	} else if (dir_entry[DOT].start_cluster == rootfs[DOT].start_cluster) {
		DPRINT("WARNING: dir_entry is rootfs, but pointers don't match");
	}
	if (dir_entry == cwd) {
		DPRINT("dir_entry is cwd");
	} else if (dir_entry[DOT].start_cluster == cwd[DOT].start_cluster) {
		DPRINT("WARNING: dir_entry is cwd, but pointers don't match");
	}

	// DDUMP(dir_entry, dir_entry->filesize, "dir_entry");
	// DDUMP(fat, vcb->sectors_per_fat * vcb->bytes_per_sector / sizeof(WORD),
	// "fat");
	DPRINT("dir_entry->filesize: %d", dir_entry->filesize);
#endif

	if (dir_entry[DOT].start_cluster == rootfs[DOT].start_cluster) {
		// The below pointer reset is incorrect. WE HAVE the stale reference.
		/*
		 * if (dir_entry != rootfs) {
		 * 	rootfs = NULL;
		 * 	rootfs = dir_entry;
		 * }
		 */
		DPRINT("dir_entry is rootfs (WARNING: Might be stale!)");
		return rootfs;
	}
	if (dir_entry[DOT].start_cluster == cwd[DOT].start_cluster) {
		// The below pointer reset is incorrect. WE HAVE the stale reference.
		/*
		 * if (dir_entry != cwd) {
		 * 	cwd = NULL;
		 * 	cwd = dir_entry;
		 * }
		 */
		DPRINT("dir_entry is cwd (WARNING: Might be stale!)");
		return cwd;
	}

	DPRINT("filesize (BEFORE): %d", dir_entry->filesize);

	// buffer read the first read on the stack, in case our pointer is out of
	// sync with disk state - we'll want to sync with disk state first before we
	// proceed. Our static reference of start_cluster will always point to the
	// same place. Disk is the true source of state (except for rootfs and cwd
	// in memory, but we've guarded and simply returned those).
	DWORD testbuf[CLUSTER_SIZE(vcb)];
	if (read_data(dir_entry->start_cluster, testbuf, 1) < 1) {
		ERR(NULL, "read_data failed");
	}
	DIRENT *de = (DIRENT *)testbuf;

	DPRINT("filesize (AFTER): %d", de->filesize);

	// calloc(3) instead of malloc(3) so we don't inadvertently write garbage to
	// disk (malloc(3) is unitialized and what we may write is larger than what
	// we may initialize).
	DWORD disksize = BYTES_TO_CLUSTER_BYTES(vcb, de->filesize);
	DPRINT("disksize: %d", disksize);
	DIRENT *dir_buffer = calloc(disksize, sizeof(BYTE));
	if (dir_buffer == NULL) {
		return NULL;
	}

	// XXX we should be able to traverse the entire chain, but we're segfaulting
	// very rarely due to (likely) a size mismatch with disk somewhere.
	WORD clusters = disksize / CLUSTER_SIZE(vcb);

	// we should read at least one cluster successfully
	if (read_data(de->start_cluster, dir_buffer, clusters) < 1) {
		ERR(NULL, "read_data failed");
	}
	DPRINT("dir_entry->filename: %s", de->filename);
	DPRINT("dir_buffer->filename[0]: %c", dir_buffer->filename[0]);

	// DDUMP(dir_buffer, dir_entry->filesize, "dir_buffer");

	DPRINT("EXIT");
	return dir_buffer;
}

// parse a filesystem path into parent dir, index, last element
// supports absolutime and relative paths by tokenizing '/'
//@param path: null term path string to parse
// param path_info: pointer to pathinfo strucutre to populate
// return MFS_SUCCESS if pass, MFS_NOT_FOUND if component is missing
// MFS_NOT_DIR if comp isnt on dir
// MFS_FAILURE on other fails
int parse_path(const char *path, PathInfo *path_info) {
	if (path == NULL) {
		INFO(MFS_FAILURE, "parse_path received NULL path.");
	}

	if (path_info == NULL) {
		INFO(MFS_FAILURE, "parse_path received NULL PathInfo.");
	}

	assert(rootfs != NULL);
	assert(cwd != NULL);

	path_info->parent_dir = NULL;
	path_info->index = -1;
	path_info->last_element = NULL;

	DIRENT *start_dir;
	DIRENT *parent_dir;
	char *saveptr, *token1, *token2;

	if (path[0] == '/') {
		DPRINT("start_dir is rootfs");
		start_dir = rootfs;
	} else {
		DPRINT("start_dir is cwd");
		start_dir = cwd;
	}
	parent_dir = start_dir;

	// strtok_r modifies the string in place, so we need to make a copy of it.
	char *path_copy = alloca(strlen(path) + 1);
	strcpy(path_copy, path);
	token1 = strtok_r(path_copy, "/", &saveptr);
	if (token1 == NULL) { // handle empty path or just "/"
		// double-confirm it's root!
		if (path[0] == '\0' ||
			(path[0] == '/' && path[1] == '\0')) { // just root
			path_info->parent_dir = start_dir;
			path_info->last_element = NULL;
			path_info->index = ROOT_INDEX; // missing - root index
			DPRINT("Path is root");
			return MFS_SUCCESS;
		} else {
			DPRINT("Path is root, but fatal error");
			return MFS_FAILURE;
		}
	}
	DPRINT("token1: %s", token1);
	// DDUMP(parent_dir, sizeof(DIRENT) * parent_dir->reclen + 1, "parent_dir");
	DPRINT("parent_dir[0].filename[0]: %c.", parent_dir[0].filename[0]);
	while (1) {
		int idx = find_in_directory(parent_dir, token1);
		DPRINT("idx: %d", idx);
		token2 = strtok_r(NULL, "/", &saveptr);

		// ignore '.' if we parse it. This would be the same directory we're
		// currently at, and we simply want to skip.
		if (token2 != NULL && strcmp(token1, ".") == 0) {
			token1 = token2;
			continue;
		}

		// xxx handle dot dot

		if (token2 == NULL) {
			// last component of path
			DPRINT("Found last component of path: %s", token1);

			// We keep cwd in memory and it's the owner of its write procedure
			// (it writes when we change cwd). There's a case where the state of
			// cwd on disk (old) doesn't match the state of cwd in memory (new),
			// because cwd hasn't written its state yet and is still in memory.
			// If we sense parent_dir is cwd (start_cluster SHOULD never
			// change), then we don't assume disk is accurate and immediately
			// assign our pointer to cwd to know its own state.
			// NOTE: Our destruction routines handle this too: we skip
			// destroying rootfs and cwd because they're the owners of their
			// state. We've already checked rootfs earlier, so the only
			// edge-case of ownership left is cwd.
			if (parent_dir[DOT].start_cluster == cwd[DOT].start_cluster) {
				DPRINT("parent_dir is cwd");
				if (parent_dir != cwd && parent_dir != rootfs) {
					destroy_dirvec(&parent_dir);
				}
				path_info->parent_dir = cwd;
			} else {
				path_info->parent_dir = parent_dir;
			}

			path_info->index = idx;
			path_info->last_element = strdup(token1);

			return MFS_SUCCESS;
		} else {
			DPRINT("token2: %s", token2);

			// idx is MFS_FAILURE when it's not at the last component
			if (idx == MFS_FAILURE) {
				DPRINT("Last component of path not found");
				return MFS_NOT_FOUND;
			}

			if (!is_directory(&parent_dir[idx])) {
				return MFS_NOT_DIR; // not a directory
			}

			DPRINT("Attempting to load_directory index: %d", idx);
			DIRENT *sub_dir = load_directory(&parent_dir[idx]);
			if (sub_dir == NULL) {
				return MFS_FAILURE;
			}

			// If the parent_dir is not the start_dir, free it
			if (parent_dir != start_dir && parent_dir != rootfs &&
				parent_dir != cwd) {
				// if (parent_dir != start_dir) {
				destroy_dirvec(&parent_dir);
			}

			parent_dir = sub_dir;
			token1 = token2;
		}
	}

	// if this is reached, something went super wrong
	return MFS_FAILURE;
}

// release resource held by pathinfo struct
// frees the last_element string
// param: path info Double pointer to the PathInfo to destroy
int destroy_path_info(PathInfo **path_info) {
	if (path_info != NULL && *path_info != NULL) {
		if ((*path_info)->last_element != NULL) {
			free((*path_info)->last_element);
			(*path_info)->last_element = NULL;
		}

		// rootfs and cwd own their pointer
		if ((*path_info)->parent_dir != rootfs &&
			(*path_info)->parent_dir != cwd) {
			if ((*path_info)->parent_dir != NULL) {
				if ((*path_info)->parent_dir[DOT].start_cluster ==
					rootfs[DOT].start_cluster) {
					DPRINT("FATAL: rootfs freed");
				}
				if ((*path_info)->parent_dir[DOT].start_cluster ==
					cwd[DOT].start_cluster) {
					DPRINT("FATAL: cwd freed");
				}

				destroy_dirvec(&(*path_info)->parent_dir);
			}
		}

		free(*path_info);
		*path_info = NULL;
	}

	return MFS_SUCCESS;
}
