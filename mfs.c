/**************************************************************
* GitHub-Name:: code-Wolfe, cheeto2003, agge3, kpowkitty
* Project:: Basic File System
*
* File:: mfs.c
*
* Description:: Implementation of various highlevel filesystem
* calls.
*
**************************************************************/

#include "mfs.h"
#include "api.h"
#include "path.h"

#include "freespace.h"
#include "macros.h"
#include "mydirent.h"
#include "rootfs.h"
#include "types.h"
#include "util.h"
#include "vcb.h"

#include <alloca.h>
#include <string.h>

// xxx we have so many pp specific errcodes, we should construct an api for them
// example:
#define PP_FAILURE -1

#define PARSE_PATH_CHECK(pathname, path_info, errcode)                         \
	do {                                                                       \
		if (pathname == NULL) {                                                \
			INFO((errcode), "NULL path name");                                 \
		}                                                                      \
                                                                               \
		/* parse path through FAT dirents. */                                  \
		(path_info) = malloc(sizeof(PathInfo));                                \
		if ((path_info) == NULL) {                                             \
			ERR((errcode), "Failed to allocate memory for PathInfo");          \
		}                                                                      \
                                                                               \
		/* get the PathInfo	*/                                                 \
		int parse_ret = parse_path(pathname, path_info);                       \
		switch (parse_ret) {                                                   \
		case -1: /* -1: general error */                                       \
			DPRINT("General error");                                           \
			destroy_path_info(&(path_info));                                   \
			ERR((errcode), "Failed to parse_path");                            \
		case -2: /* -2: path not found */                                      \
			DPRINT("Path not found");                                          \
			destroy_path_info(&(path_info));                                   \
			INFO((errcode), "Path not found");                                 \
		case -3: /* -3: not a directory */                                     \
			DPRINT("Not a directory");                                         \
			destroy_path_info(&(path_info));                                   \
			INFO((errcode), "Not a directory");                                \
		default:                                                               \
			break;                                                             \
		}                                                                      \
                                                                               \
		/* path_info should be populated, guard if it's not */                 \
		/* xxx which of these conditions are root? */                          \
		if ((path_info)->parent_dir == NULL) {                                 \
			/* xxx always an issue */                                          \
			ERR((errcode), "Parent directory is NULL.");                       \
		}                                                                      \
	} while (0)

int rmdir_impl(const char *pathname, int free) {
	// parse path to locate directory to remove
	PathInfo *path_info;
	DPRINT("PARSE_PATH_CHECK entered");
	PARSE_PATH_CHECK(pathname, path_info, MFS_FAILURE);
	DPRINT("PARSE_PATH_CHECK exited");

	DPRINT("PathInfo check entered");
	// dont remove root
	if (path_info->last_element == NULL) {
		destroy_path_info(&path_info);
		WARN(MFS_FAILURE, "Cannot remove root directory");
	}

	// does directory exist
	if (path_info->index == MFS_NOT_FOUND) {
		destroy_path_info(&path_info);
		INFO(MFS_FAILURE, "Directory not found");
	}
	DPRINT("PathInfo check exited");

	DIRENT *parent_dir = path_info->parent_dir;
	int dir_index = path_info->index;

	// Handle special directories . and ..
	if (strcmp(path_info->last_element, ".") == 0 ||
		strcmp(path_info->last_element, "..") == 0) {
		destroy_path_info(&path_info);
		WARN(MFS_FAILURE, "Cannot remove . or .. directories");
	}

	DPRINT("Directory to remove: %s", path_info->last_element);
	DPRINT("Directory index in parent: %d", dir_index);

	// verify that its a directory
	DPRINT("Directory check entered");
	if (!is_directory(&parent_dir[dir_index])) {
		destroy_path_info(&path_info);
		INFO(MFS_FAILURE, "not a directory");
	}
	DPRINT("Directory check exited");

	// load directory to check if its empty
	DPRINT("Loading directory to check if empty");
	DIRENT *dir_to_remove = load_directory(&parent_dir[dir_index]);
	if (dir_to_remove == NULL) {
		destroy_path_info(&path_info);
		ERR(MFS_FAILURE, "Failed to load directory");
	}

	DPRINT("parent_dir[dir_index].filename[0]: \"%c\".",
		   parent_dir[dir_index].filename[0]);
	// check if directory is empty (only has . and ..)
	// CREATEDIR_SIZE of 2
	DPRINT("Checking if directory is empty");
	DPRINT("CREATEDIR_SIZE: %d", CREATEDIR_SIZE);
	DPRINT("dir_to_remove[CREATEDIR_SIZE].filename[0]: %d",
		   dir_to_remove[CREATEDIR_SIZE].filename[0]);

	if (dir_to_remove[CREATEDIR_SIZE].filename[0] != DIR_TERMINATE) {
		destroy_dirvec(&dir_to_remove);
		destroy_path_info(&path_info);
		WARN(MFS_FAILURE, "Directory not empty");
	}
	DPRINT("Directory is empty");

	// Don't allow removing current working directory
	if (cwd == dir_to_remove) {
		destroy_dirvec(&dir_to_remove);
		destroy_path_info(&path_info);
		WARN(MFS_FAILURE, "Cannot remove current working directory");
	}

	// Free the chain of the directory (only if passed free flag).
	// NOTE: We guard this behind a free flag, so that we can use our rmdir
	// logic in two places:
	// 	(1) In fs_rmdir to actually remove the directory, including freeing the
	// 	resources on disk.
	// 	(2) In fs_mv to remove the directory from its src parent, but not free
	// the 	resources on disk (which dest will inherit).
	if (free) {
		DPRINT("Freeing FAT chain for directory");
		WORD start_cluster = parent_dir[dir_index].start_cluster;
		int result = free_release(start_cluster);
		if (result != MFS_SUCCESS) {
			DPRINT("Failed to free_release(%d).", start_cluster);
			destroy_dirvec(&dir_to_remove);
			destroy_path_info(&path_info);
			ERR(MFS_FAILURE, "Failed to release directory clusters");
		}
		DPRINT("FAT chain freed successfully");
	}

	// mark directory as unused in parent - completely clear the entry
	DPRINT("Marking directory entry as unused");
	memset(&parent_dir[dir_index], 0,
		   sizeof(DIRENT)); // Zero out the entire entry
	parent_dir[dir_index].filename[0] =
		DIR_UNUSED; // Then set first byte to DIR_UNUSED

	// update parent's reclen
	DPRINT("parent_dir[DOT].reclen before: %d.", parent_dir[DOT].reclen);
	parent_dir[DOT].reclen--;
	DPRINT("parent_dir[DOT].reclen after: %d.", parent_dir[DOT].reclen);

	// update parent's children's DOT_DOT reclen
	reclen_decrement(parent_dir);

	// write updated parent back to disc
	DPRINT("Writing updated parent directory to disk.");
	WORD parent_start_cluster = parent_dir[DOT].start_cluster;
	DPRINT("Parent start cluster: %d.", parent_start_cluster);

	// should read atleast 1 cluster
	if (write_data(parent_start_cluster, parent_dir, INVALID_WORD) < 1) {
		destroy_dirvec(&dir_to_remove);
		destroy_path_info(&path_info);
		ERR(MFS_FAILURE, "Failed to write parent directory.");
	}
	DPRINT("Parent directory updated on disk");

	// update the grandparent's copy of the parent we just removed a directory
	// from
	DIRENT *gp;
	if (parent_dir[DOT_DOT].start_cluster == rootfs->start_cluster) {
		gp = rootfs;
	} else if (parent_dir[DOT_DOT].start_cluster == cwd->start_cluster) {
		gp = cwd;
	} else {
		gp = load_directory(&parent_dir[DOT_DOT]);
		if (gp == NULL) {
			destroy_dirvec(&dir_to_remove);
			destroy_path_info(&path_info);
			DPRINT("Failed to load_directory gp.");
			ERR(MFS_FAILURE, "Failed to load_directory().");
		}
	}

	int idx;
	if ((idx = find_de(gp, parent_dir[DOT])), idx < 0) {
		destroy_dirvec(&dir_to_remove);
		destroy_path_info(&path_info);
		DPRINT("Failed to find_de on gp.");
		ERR(MFS_FAILURE, "Failed to find_de.");
	}

	gp[idx].reclen--;

	// update gp's change on disk
	if (write_data(gp[DOT].start_cluster, gp, INVALID_WORD) < 1) {
		destroy_dirvec(&dir_to_remove);
		destroy_path_info(&path_info);
		ERR(MFS_FAILURE, "Failed to write gp directory.");
	}

	// cleanup
	DPRINT("Cleanup");
	destroy_dirvec(&dir_to_remove);
	destroy_path_info(&path_info);

	DPRINT("rmdir Success");
	return MFS_SUCCESS;
}

int fs_mv(const char *src, const char *dest) {
	if (src == NULL) {
		ERR(MFS_FAILURE, "Must have src pathname.");
	}

	if (dest == NULL) {
		ERR(MFS_FAILURE, "Must have dest pathname.");
	}

	// Check src:
	PathInfo *src_path_info;
	DPRINT("src: PARSE_PATH_CHECK entered.");
	PARSE_PATH_CHECK(src, src_path_info, MFS_FAILURE);
	DPRINT("src: PARSE_PATH_CHECK exited.");

	if (src_path_info->last_element == NULL) {
		destroy_path_info(&src_path_info);
		ERR(MFS_FAILURE, "Cannot mv root.");
	}

	if (src_path_info->index == MFS_NOT_FOUND) {
		destroy_path_info(&src_path_info);
		ERR(MFS_FAILURE, "src not found.");
	}

	// Check dest:
	PathInfo *dest_path_info;
	DPRINT("dest: PARSE_PATH_CHECK entered.");
	PARSE_PATH_CHECK(dest, dest_path_info, MFS_FAILURE);
	DPRINT("dest: PARSE_PATH_CHECK exited.");

	// case: dest is root: fail
	if (dest_path_info->last_element == NULL) {
		destroy_path_info(&src_path_info);
		destroy_path_info(&dest_path_info);
		ERR(MFS_FAILURE, "dest cannot be root.");
	}

	// case: dest doesn't exist: fail
	if (dest_path_info->index != MFS_NOT_FOUND) {
		destroy_path_info(&src_path_info);
		destroy_path_info(&dest_path_info);
		ERR(MFS_FAILURE, "dest already exists.");
	}

	// src and dest are valid: perform operation
	// append src to dest's parent
	int valid;
	int res = dir_append(&dest_path_info->parent_dir,
						 src_path_info->parent_dir[src_path_info->index],
						 src_path_info->last_element, &valid);
	if (res < 0) {
		DPRINT("Failed to dir_append.");
		destroy_path_info(&src_path_info);
		destroy_path_info(&dest_path_info);
		ERR(res, "dir_append failed.");
	}

	// update src's DOT_DOT to match it's new parent
	DPRINT("src_path_info filename[0]: %c.",
		   src_path_info->parent_dir[src_path_info->index].filename[0]);
	DIRENT *child =
		load_directory(&src_path_info->parent_dir[src_path_info->index]);
	if (child == NULL) {
		DPRINT("Failed to load_directory on child.");
		ERR(MFS_FAILURE, "Failed to load_directory().");
	}
	DIRENT parent = dest_path_info->parent_dir[DOT];
	// update the COPY of parent inside child
	child[DOT_DOT].mode = parent.mode;
	child[DOT_DOT].uid = parent.uid;
	child[DOT_DOT].gid = parent.gid;
	child[DOT_DOT].flags = parent.flags;
	child[DOT_DOT].attr = parent.attr;
	child[DOT_DOT].ctime = parent.ctime;
	child[DOT_DOT].cdate = parent.cdate;
	child[DOT_DOT].atime = parent.atime;
	child[DOT_DOT].adate = parent.adate;
	child[DOT_DOT].wtime = parent.wtime;
	child[DOT_DOT].wdate = parent.wdate;
	child[DOT_DOT].start_cluster = parent.start_cluster;
	DPRINT("child[DOT_DOT].reclen before: %d.", child[DOT_DOT].reclen);
	DPRINT("parent.reclen before: %d.", parent.reclen);
	child[DOT_DOT].reclen = parent.reclen;
	DPRINT("child[DOT_DOT].reclen after: %d.", child[DOT_DOT].reclen);
	child[DOT_DOT].filesize = parent.filesize;

	// do not write to memory if cwd -- we save this for system exit
	// do not check if rootfs here, we've exited out of the function already
	// if it was rootfs
	if (child != cwd) {
		int ret;
		if ((ret = write_data(child[DOT].start_cluster, child, INVALID_WORD)),
			ret == MFS_FAILURE) {
			ERR(MFS_FAILURE, "Failed to write_data in dir_update.");
		}
	}

	// sever src from it's parent
	if ((res = rmdir_impl(src, 0)), res != MFS_SUCCESS) {
		DPRINT("Failed to fs_rmdir(%s).", src_path_info->last_element);
		ERR(MFS_FAILURE, "Failed to fs_rmdir().");
	}

	// cleanup:
	if ((res = destroy_path_info(&src_path_info)), res != MFS_SUCCESS) {
		ERR(MFS_FAILURE, "Failed to destroy_path_info.");
	}

	if ((res = destroy_path_info(&dest_path_info)), res != MFS_SUCCESS) {
		ERR(MFS_FAILURE, "Failed to destroy_path_info.");
	}

	return MFS_SUCCESS;
}

int dir_extend(DIRENT **dirvec, DWORD size) {
	DPRINT("dir_extend entered");

	// guard against bad starting state
	if (dirvec == NULL || *dirvec == NULL) {
		ERR(MFS_FAILURE, "dir_extend: NULL directory");
	}

	// get the expected size (set elsewhere). This function simply checks if a
	// dirvec needs to be extended on disk based on its filesize and doesn't
	// worry about the extras on how the current size of disk was allocated, or
	// how the current filesize was set.
	DWORD expect_size = size;
	WORD start_cluster = (*dirvec)[DOT].start_cluster;
	DPRINT("dir_extend: Need to extend directory at cluster %d", start_cluster);
	DPRINT("expect_size: %d.", expect_size);

	// use free_grow to extend
	// this does nothing if there's nothing to grow, so we simply return success
	// in that case.
	Chunk *chunk = free_grow(start_cluster, expect_size);
	if (chunk == NULL) {
		// We don't care about why Chunk is NULL here. free_grow is responsible
		// for logging its errors - we only care about if the cluster was grown
		// or not.
		// First success condition: We did not grow the directory vector on
		// disk.
		// DRESERVED(vcb, fat);
		DPRINT("Not grown");
		return MFS_SUCCESS;
	}

	// Chunk's buffer will have all zeroes. We commit to zero out the disk if
	// there was already data there.
	// XXX We may not need to do this, since DIR_TERMINATE will mark the end of
	// this directory vector. We do it simply as a guarantee for now.
	DPRINT("Begin: free_commit");
	if (free_commit(&chunk) != MFS_SUCCESS) {
		ERR(MFS_FAILURE, "dir_extend: Failed to commit new clusters");
	}
	DPRINT("End: free_commit");

	DRESERVED(vcb, fat);

	// XXX Using reclen because large filesize is spamming out debug
	// DDUMP(rootfs, sizeof(DIRENT) * (rootfs[DOT].reclen + 1), "rootfs");
	// DDUMP(cwd, sizeof(DIRENT) * (cwd[DOT].reclen + 1), "cwd");

	/** @note We don't write_data in dir_extend. The caller is responsible for
	 * writing their data - we simply grow what they're allocated by freespace
	 * on disk. */

	// If we've reached this point, then we've grown the allocated space for
	// this directory. It's old pointer now doesn't have enough space for what
	// we've grown to. We need to calloc(3) new memory and update its pointer.
#ifdef DIR_EXTEND_INPROG
	if (*dirvec == rootfs) {
		rootfs = NULL;
	}
	if (*dirvec == cwd) {
		cwd = NULL;
	}
	DWORD conv = BYTES_TO_CLUSTERS(vcb, expect_size);
	conv *= CLUSTER_SIZE(vcb);
	// XXX Gracefully handle when the buffer is less than what write/read
	// expect. We should not have to allocate in sizes of what write/read
	// expect - that's prone to breaking.
	*dirvec = realloc(*dirvec, conv);
	if (rootfs == NULL) {
		rootfs = *dirvec;
	}
	if (cwd == NULL) {
		cwd = *dirvec;
	}
#endif
	// Second success condition: We grew the directory vector on disk.
	DPRINT("dir_extend: Directory extended successfully");
	return MFS_SUCCESS;
}

#ifndef DIR_EXTEND_INPROG
int dir_mem_extend(DIRENT **dirvec, DWORD orig_size) {
	if (dirvec == NULL || *dirvec == NULL) {
		ERR(MFS_FAILURE, "Can't reallocate a NULL directory vector");
	}

	// we always round up to the next cluster, so we can read in clusters from
	// disk (and not buffer overflow)
	DWORD new_size = BYTES_TO_CLUSTER_BYTES(vcb, (*dirvec)[DOT].filesize);

	DPRINT("BEFORE: rootfs address=%p, cwd address=%p, dirvec address=%p, "
		   "dirvec filesize=%d, orig_size=%d, new_size=%d",
		   rootfs, cwd, dirvec, (*dirvec)[DOT].filesize, orig_size, new_size);

	// we make the guarantee/assumption that our directory memory buffers will
	// have at least the clusters they're allocated on disk to read/write
	// into/from
	if (orig_size >= new_size) {
		DPRINT("Directory vector did not need to be resized");
		return MFS_SUCCESS;
	}

	// create new allocated region in memory with updated filesize
	DIRENT *new_dirvec = calloc(new_size, sizeof(BYTE));
	if (new_dirvec == NULL) {
		DPRINT("Failed to calloc(3).");
		ERR(MFS_FAILURE, "Failed to calloc(3).");
	}

	// copy the old information into the newly allocated space
	memcpy(new_dirvec, *dirvec, orig_size);

	if (rootfs == *dirvec) {
		DPRINT("dirvec is rootfs");
		rootfs = new_dirvec;
	}
	if (cwd == *dirvec) {
		DPRINT("dirvec is cwd");
		cwd = new_dirvec;
	}

	// free the old memory and reassign the pointer to the newly allocated
	// space
	free(*dirvec);

	*dirvec = new_dirvec;

	DPRINT("AFTER: rootfs address=%p, cwd address=%p, dirvec address=%p, "
		   "dirvec filesize=%d, orig_size=%d, new_size=%d",
		   rootfs, cwd, dirvec, (*dirvec)[DOT].filesize, orig_size, new_size);

	return MFS_SUCCESS;
}
#endif

int dir_trim(DIRENT *dirvec, DIRENT pde) {
	if (!dirvec) {
		ERR(MFS_FAILURE, "dir_trim: NULL directory");
	}
	// read meta data
	DWORD start_cluster = dirvec[DOT].start_cluster;
	DWORD old_size = dirvec[DOT].filesize;
	WORD old_reclen = dirvec[DOT].reclen;

	// determine cap and buf size
	size_t max_entries = old_size / sizeof(DIRENT);
	size_t buf_entries = (size_t)old_reclen + 1;

	// collect active entries into buf
	DIRENT *tmp = calloc(buf_entries, sizeof(DIRENT));
	if (!tmp) {
		ERR(MFS_FAILURE, "dir_trim: calloc(tmp) failed");
	}
	size_t kept = 0;
	for (size_t i = 0; i < max_entries; i++) {
		DIRENT *e = &dirvec[i];
		if (e->filename[0] == DIR_TERMINATE) {
			tmp[kept++] = *e;
			break;
		}
		if ((uint8_t)e->filename[0] != DIR_UNUSED) {
			tmp[kept++] = *e;
		}
	}

	// ensure a single term
	if (kept == 0 || tmp[kept - 1].filename[0] != DIR_TERMINATE) {
		if (kept < buf_entries) {
			tmp[kept++].filename[0] = DIR_TERMINATE;
		} else {
			free(tmp);
			ERR(MFS_FAILURE, "dir_trim: no space for DIR_TERMINATE");
		}
	}

	// compting new on disk size
	DWORD data_bytes = kept * sizeof(DIRENT);
	WORD needed_clusters = BYTES_TO_CLUSTERS(vcb, data_bytes);
	DWORD new_size = (DWORD)needed_clusters * CLUSTER_SIZE(vcb);

	// build a full cluster aligned buf to write
	BYTE *new_buf = calloc(new_size, 1);
	if (!new_buf) {
		free(tmp);
		ERR(MFS_FAILURE, "dir_trim: calloc(new_buf) failed");
	}
	memcpy(new_buf, tmp, kept * sizeof(DIRENT));
	free(tmp);

	// shrink the FAT chain to exac cluster
	if (free_shrink(start_cluster, new_size) != MFS_SUCCESS) {
		DPRINT("dir_trim: free_shrink failed, continuing anyway");
	}

	// write only the trimmed clusters back
	int wrote = write_data(start_cluster, new_buf, needed_clusters);
	DPRINT("dir_trim: write_data returned %d (wanted %d)", wrote,
		   needed_clusters);
	if (wrote < 0) {
		free(new_buf);
		ERR(MFS_FAILURE, "dir_trim: write_data outright failed");
	}
	free(new_buf);

	// update in memory and notify parent
	dirvec[DOT].reclen = kept - 1;
	dirvec[DOT].filesize = new_size;
	if (dir_update(dirvec, pde) != MFS_SUCCESS) {
		DPRINT("dir_trim: dir_update failed, but continuing");
	}
	return MFS_SUCCESS;
}

int dir_update(DIRENT *pdirvec, DIRENT gpdirent) {
	// XXX graceful error instead
	assert(rootfs != NULL);
	assert(cwd != NULL);
	assert(pdirvec != NULL);

	if (!valid_dirent(gpdirent)) {
		DPRINT("Invalid gpdirent");
		ERR(MFS_FAILURE, "Invalid gpdirent");
	}

	// pre: cdirvec is loaded in memory
	DIRENT self = pdirvec[DOT];
	WORD gpstart = gpdirent.start_cluster;

	DIRENT *gpptr;
	DIRENT *pptr;
	int idx = 0;

	DPRINT("pparent_cluster: %d", gpstart);

	// figure out state of pptr
	if (self.start_cluster == rootfs[DOT].start_cluster) {
		DPRINT("parent is rootfs.");
		pptr = rootfs;
	} else if (self.start_cluster == cwd[DOT].start_cluster) {
		DPRINT("parent is cwd.");
		pptr = cwd;
	} else {
		DPRINT("parent is NOT global.");
		pptr = pdirvec;
	}

	// figure out state of gpptr
	if (gpstart == rootfs[DOT].start_cluster) {
		gpptr = rootfs;
		DPRINT("grandparent is rootfs.");
	} else if (gpstart == cwd[DOT].start_cluster) {
		gpptr = cwd;
		DPRINT("grandparent is cwd.");
	} else {
		DPRINT("grandparent is NOT global");
		gpptr = load_directory(&gpdirent);

		if (gpptr == NULL) {
			ERR(MFS_FAILURE, "Failed to load_directory(&ppdirent).");
		}
	}

	if (pptr == rootfs) {
		idx = 1; // update its dot_dot copy of itself
	}

	// Now we get the parent's index inside parent parent, UNLESS we were root
	// in which, idx is set to 1.
	DPRINT("self.filename: \"%s\".", self.filename);
	if (idx != 1) {
		if ((idx = find_de(gpptr, self)), idx == MFS_FAILURE) {
			ERR(idx, "Failed to find_in_directory in dir_update.");
		}
	}
	DPRINT("idx: %d.", idx);
	DPRINT("gpptr[DOT].filename: %s", (char *)gpptr[DOT].filename);

	// ppptr == grandparent or parent parent
	// self == parent
	// idx == parent's idx inside parent parent
	// update the COPY of parent inside parent parent
	gpptr[idx].mode = self.mode;
	gpptr[idx].uid = self.uid;
	gpptr[idx].gid = self.gid;
	gpptr[idx].flags = self.flags;
	gpptr[idx].attr = self.attr;
	gpptr[idx].ctime = self.ctime;
	gpptr[idx].cdate = self.cdate;
	gpptr[idx].atime = self.atime;
	gpptr[idx].adate = self.adate;
	gpptr[idx].wtime = self.wtime;
	gpptr[idx].wdate = self.wdate;
	gpptr[idx].start_cluster = self.start_cluster;
	gpptr[idx].filesize = self.filesize;

	DPRINT("gpptr[idx].reclen before: %d.", gpptr[idx].reclen);
	DPRINT("self.reclen before: %d.", self.reclen);
	gpptr[idx].reclen = self.reclen;
	DPRINT("gpptr[idx].reclen after: %d.", gpptr[idx].reclen);
	DPRINT("self.reclen after: %d.", self.reclen);

	// only write data and destroy if not rootfs or cwd - they own their write
	// and destroy procedures.
	if (gpptr != cwd && gpptr != rootfs) {
		int ret;
		if ((ret = write_data(gpstart, gpptr, INVALID_WORD)),
			ret == MFS_FAILURE) {
			ERR(MFS_FAILURE, "Failed to write_data in dir_update.");
		}
		destroy_dirvec(&gpptr);
	}

	DPRINT("Successful dir_update.");
	// DDUMP(pdirvec, sizeof(DIRENT) * (pdirvec[DOT].reclen + 1), "gpptr");
	DRESERVED(vcb, fat);

	return MFS_SUCCESS;
}

int dir_append(DIRENT **pdirvec, DIRENT cdirent, const char *name, int *valid) {
#ifdef DEBUG
	if (*pdirvec == cwd) {
		DPRINT("PDIRVEC IS CWD");
	}
	if (*pdirvec == rootfs) {
		DPRINT("PDIRVEC IS ROOTFS");
	}
#endif

	// BEGIN: guard against invalid state
	if (pdirvec == NULL || *pdirvec == NULL || name == NULL || valid == NULL) {
		INFO(MFS_FAILURE,
			 "Attempted directory entry append with NULL arguments");
	}

	// don't append an invalid DE
	if (!valid_dirent(cdirent)) {
		INFO(MFS_FAILURE, "Attempted directory entry append of invalid child "
						  "directory entry");
	}
	// END: guard against invalid state

	// BEGIN: Set child's dot name as its actual name.
	// copy the child's name to parent into the caller's provided DE (previously
	// dot to the child).
	DPRINT("child name expected: \"%s\".", name);
	DPRINT("child name before: \"%s\".", cdirent.filename);

	int len = strlen(name);
	if (len > FILENAME_SIZE - 1) { // NULL-terminator
		INFO(MFS_FAILURE, "Attempted directory entry append of unsupported "
						  "name length (too long)");
	}

	for (int i = 0; i < len; i++) {
		cdirent.filename[i] = name[i];
	}
	cdirent.filename[len] = '\0'; // NULL-terminate

	// match calloc(2) - how filename was allocated if we didn't overwrite
	for (int i = len + 1; i < FILENAME_SIZE; i++) {
		cdirent.filename[i] = 0;
	}

	DPRINT("child name after: \"%s\".", cdirent.filename);
	// END: Set child's dot name as its actual name.

	// BEGIN: Setup local variables we'll use.
	// start clusters of parent and child
	WORD pstart = (*pdirvec)[DOT].start_cluster;
	WORD cstart = cdirent.start_cluster;

	// the amount of bytes this directory occupies (including DIR_TERMINATE DE).
	DWORD pdirsize = dirsize(*pdirvec);

	// the amount of bytes rounded up to the next cluster this directory (could)
	// occupy.
	DWORD pdiskrem = BYTES_TO_CLUSTER_BYTES(vcb, (*pdirvec)[DOT].filesize);

	// our index to return for where child is appended
	int idx = 0;

	// our flag on whether parents pointer is valid (it wasn't reallocated to a
	// new size)
	*valid = 1;

	DPRINT("BEFORE: pstart=%u, cstart=%u, pfilesize=%u, pdirsize=%u, "
		   "pdiskrem=%u, preclen=%u, paddress=%p",
		   pstart, cstart, (*pdirvec)[DOT].filesize, pdirsize, pdiskrem,
		   (*pdirvec)[DOT].reclen, *pdirvec);
	// END: Setup local variables we'll use.

	// BEGIN: Append the directory on disk.
	// Case 1: There's unused directories in this directory we can simply
	// replace with child to be appended.
	int unused;
	if (unused = find_unused(*pdirvec), unused >= CREATEDIR_SIZE) {
		DPRINT("Found unused: %d", unused);
		(*pdirvec)[unused] = cdirent;
		idx = unused;

		// Case 2: We can expand this directory up to its currently allocated
		// disk space (that it doesn't yet occupy).
	} else if (pdirsize + sizeof(DIRENT) <= pdiskrem) {
		int term = find_term(*pdirvec);
		assert(term >= CREATEDIR_SIZE);
		DPRINT("Found space in current disk allocation: %d", term);
		idx = term;
		(*pdirvec)[term++] = cdirent;
		(*pdirvec)[term].filename[0] = (BYTE)DIR_TERMINATE;

		// only increase filesize to match full disk space remaining if we
		// actually need to grow filesize to meet it; e.g., we could have a case
		// (rootfs), where our allocated filesize in parent's DE is already
		// larger than the disk space of the DEs it holds - we wouldn't
		// increment filesize when we're still under filesize. If we do,
		// however, need to "grow" filesize to its full disk space remaining
		// (because we didn't have enough filesize for child DE, but we had disk
		// space remaining), then we would increase filesize the size of the DE
		// appended.
		if ((*pdirvec)[DOT].filesize < pdirsize + sizeof(DIRENT)) {
			DPRINT("pdiskrem was greater than current pdirsize: "
				   "pdiskrem=%d, prevsize=%d, newsize=%d",
				   pdiskrem, (*pdirvec)[DOT].filesize,
				   (*pdirvec)[DOT].filesize + sizeof(DIRENT));
			(*pdirvec)[DOT].filesize += sizeof(DIRENT);
		}

		// Case 3: We need to grow this directory on disk (and in memory too if
		// we've grown).
		// NOTE: We should have already confirmed the directory can't be
		// expanded to its current disk space (rounded up to clusters it's
		// allocated, but doesn't occupy), so we never enter grow without a
		// necessity to grow - we make that assumption.
	} else {
		DPRINT("BEGIN: Need to extend disk allocation");
		DWORD expect = (*pdirvec)[DOT].filesize + sizeof(DIRENT);

		DPRINT("dir_extend (BEFORE): start_cluster=%d, filesize=%d, expect=%d",
			   pstart, (*pdirvec)[DOT].filesize, expect);

		// in this case, we should have grown to our full disk space - this is a
		// fatal invalid state we can't handle
		assert(expect > pdiskrem);

		// use free_grow to extend
		Chunk *chunk = free_grow(pstart, expect);
		if (chunk == NULL) {
			// We don't care about why Chunk is NULL here. free_grow is
			// responsible for logging its errors - we only care about if the
			// cluster was grown or not.
			DRESERVED(vcb, fat);
			DPRINT("Not grown");
			ERR(MFS_FAILURE,
				"Unable to grow filesystem to append directory entry");
		}

		// Chunk's buffer will have all zeroes. We commit to zero out the disk
		// if there was already data there.
		DPRINT("Begin: free_commit");
		if (free_commit(&chunk) != MFS_SUCCESS) {
			ERR(MFS_FAILURE, "dir_extend: Failed to commit new clusters");
		}
		DRESERVED(vcb, fat);
		DPRINT("End: free_commit");

		// xxx confirm size is valid

		// we always have space for an extra entry, because we always allocate
		// space for DIR_TERMINATE. If we've reached this condition, then we
		// always replace DIR_TERMINATE with our new DE. We'll allocate memory
		// later after we've done everything else we need to do. We want to
		// contain a reallocation to as little surface area as possible.
		*valid = 0;

		// this is a SAFE way to index, because we're only appending a DE, so we
		// know a maximum threshold of what we could have resized (+1 DE of our
		// previous size).
		idx = ((*pdirvec)[DOT].filesize / sizeof(DIRENT)) - 1;

		// assert that our idx is a correct assumption - our state is invalid
		// otherwise.
		assert((*pdirvec)[idx].filename[0] == (BYTE)DIR_TERMINATE);

		(*pdirvec)[idx] = cdirent;
		(*pdirvec)[DOT].filesize = expect;

		DPRINT("dir_extend (AFTER): start_cluster=%d, filesize=%d, expect=%d, "
			   "idx=%d",
			   pstart, (*pdirvec)[DOT].filesize, expect, idx);

		DPRINT("END: Need to extend disk allocation");
	}
	// END: Append the directory on disk.

	// BEGIN: Update record length.
	DPRINT("parent dirvec[DOT] reclen before: %d.", (*pdirvec)[DOT].reclen);
	(*pdirvec)[DOT].reclen++;
	DPRINT("parent dirvec[DOT] reclen after: %d.", (*pdirvec)[DOT].reclen);
	// END: Update record length.

	// BEGIN: Update other instances of our append
	DIRENT self = (*pdirvec)[DOT];
	// update our children's dot dot entries of our new dot entry
	int uidx = CREATEDIR_SIZE - 1;
	DWORD usize = CREATEDIR_SIZE * sizeof(DIRENT);
	while (usize < self.filesize) {
		if ((*pdirvec)[uidx].filename[0] == (BYTE)DIR_TERMINATE) {
			break;
		}
		if ((*pdirvec)[uidx].filename[0] == (BYTE)DIR_UNUSED) {
			uidx++;
			continue;
		}

		DIRENT *cptr = load_directory(&(*pdirvec)[uidx]);
		if (cptr != NULL) {
			// only update directories (loading files will return NULL). Only
			// directories have information about parent.
			cptr[DOT_DOT].mode = self.mode;
			cptr[DOT_DOT].uid = self.uid;
			cptr[DOT_DOT].gid = self.gid;
			cptr[DOT_DOT].flags = self.flags;
			cptr[DOT_DOT].attr = self.attr;
			cptr[DOT_DOT].ctime = self.ctime;
			cptr[DOT_DOT].cdate = self.cdate;
			cptr[DOT_DOT].atime = self.atime;
			cptr[DOT_DOT].adate = self.adate;
			cptr[DOT_DOT].wtime = self.wtime;
			cptr[DOT_DOT].wdate = self.wdate;
			cptr[DOT_DOT].filesize = self.filesize;

			if (cptr != rootfs && cptr != cwd) {
				int ret;
				if ((ret = write_data(cptr[DOT].start_cluster, cptr,
									  INVALID_WORD)),
					ret == MFS_FAILURE) {
					ERR(MFS_FAILURE, "Failed to write_data in dir_update.");
				}
				destroy_dirvec(&cptr);
			}
		}

		uidx++;
		usize += sizeof(DIRENT);

		DPRINT("uidx=%d, usize=%d", uidx, usize);
	}

	// update our parent of our new dot entry
	DIRENT *gpptr;
	if ((*pdirvec)[DOT_DOT].start_cluster == rootfs[DOT].start_cluster) {
		DPRINT("grandparent is rootfs");
		gpptr = rootfs;
	} else if ((*pdirvec)[DOT_DOT].start_cluster == cwd[DOT].start_cluster) {
		DPRINT("grandparent is cwd");
		gpptr = cwd;
	} else {
		DPRINT("grandparent is NOT a global");
		gpptr = load_directory(&(*pdirvec)[DOT_DOT]);

		if (gpptr == NULL) {
			ERR(MFS_FAILURE, "Failed to load_directory(&ppdirent).");
		}
	}
	DPRINT("pdirvec[DOT_DOT].start_cluster: %d",
		   (*pdirvec)[DOT_DOT].start_cluster);
	DPRINT("rootfs[DOT].start_cluster: %d", rootfs[DOT].start_cluster);
	DPRINT("cwd[DOT].start_cluster: %d", cwd[DOT].start_cluster);

	int gpidx = 0;
	if (*pdirvec == rootfs) {
		gpidx = 1;
	} else {
		gpidx = find_de(gpptr, (*pdirvec)[DOT]);
		if (gpidx == MFS_FAILURE) {
			ERR(gpidx, "Failed to find_in_directory in dir_update.");
		}
	}

	// ppptr == grandparent or parent parent
	// self == parent
	// idx == parent's idx inside parent parent
	// update the COPY of parent inside parent parent
	DPRINT("gpidx=%d", gpidx);
	gpptr[gpidx].mode = self.mode;
	gpptr[gpidx].uid = self.uid;
	gpptr[gpidx].gid = self.gid;
	gpptr[gpidx].flags = self.flags;
	gpptr[gpidx].attr = self.attr;
	gpptr[gpidx].ctime = self.ctime;
	gpptr[gpidx].cdate = self.cdate;
	gpptr[gpidx].atime = self.atime;
	gpptr[gpidx].adate = self.adate;
	gpptr[gpidx].wtime = self.wtime;
	gpptr[gpidx].wdate = self.wdate;
	gpptr[gpidx].filesize = self.filesize;

	DPRINT("gpptr[idx].reclen before: %d.", gpptr[gpidx].reclen);
	DPRINT("self.reclen before: %d.", self.reclen);
	gpptr[gpidx].reclen = self.reclen;
	DPRINT("gpptr[idx].reclen after: %d.", gpptr[gpidx].reclen);
	DPRINT("self.reclen after: %d.", self.reclen);

	// only write data and destroy if not rootfs or cwd - they own their write
	// and destroy procedures.
	if (gpptr != cwd && gpptr != rootfs) {
		DPRINT("GP FILESIZE: %d", gpptr[DOT].filesize);
		DWORD clamp = BYTES_TO_CLUSTER_BYTES(vcb, gpptr[DOT].filesize);
		int ret;
		if ((ret = write_data(gpptr[DOT].start_cluster, gpptr, clamp)),
			ret == MFS_FAILURE) {
			ERR(MFS_FAILURE, "Failed to write_data in dir_update.");
		}
		destroy_dirvec(&gpptr);
	}

	// update all children's DOT_DOT copy of the parent to the parent's new
	// reclen.
	// END: Update other instances of our append

	// BEGIN: Update memory space and write to disk (DANGEROUS).
// guard debug condition checks - only for debug mode
#ifdef DEBUG
	if (*pdirvec == rootfs) {
		DPRINT("pdirvec is rootfs.");
	}
	if (*pdirvec == cwd) {
		DPRINT("pdirvec is cwd.");
	}
#endif

	if (!(*valid)) {
		dir_mem_extend(pdirvec, (*pdirvec)[0].filesize - sizeof(DIRENT));
	}

	if (*pdirvec != rootfs && *pdirvec != cwd) {
		write_data(pstart, *pdirvec, INVALID_WORD);
	}
	// END: Update memory space and write to disk (DANGEROUS).

	DPRINT("Successful dir_append.");

	return idx;
}

int reclen_increment(DIRENT *pdirvec) {
	if (pdirvec == NULL) {
		ERR(MFS_FAILURE, "pdirvec was NULL.");
	}

	int idx = 2; // skip . and .. entries
	DIRENT *current;

	while (idx < pdirvec[DOT].reclen) {
		DPRINT("idx: %d.", idx);
		// load the directory
		if ((current = load_directory(&pdirvec[idx])), current == NULL) {
			ERR(MFS_FAILURE, "Failed to load_directory().");
		}

		// update DOT_DOT reclen
		current[DOT_DOT].reclen++;

		// write back to disk
		int read;
		if ((read =
				 write_data(current[DOT].start_cluster, current, INVALID_WORD)),
			read < 0) {
			ERR(MFS_FAILURE, "Failed to write_data().");
		}
		destroy_dirvec(&current);
		idx++;
	}

	return MFS_SUCCESS;
}

int reclen_decrement(DIRENT *pdirvec) {
	if (pdirvec == NULL) {
		ERR(MFS_FAILURE, "pdirvec was NULL.");
	}

	int idx = 2; // skip . and .. entries
	DIRENT *current;

	while (idx < pdirvec[DOT].reclen) {
		DPRINT("idx: %d.", idx);
		// load the directory
		if ((current = load_directory(&pdirvec[idx])), current == NULL) {
			ERR(MFS_FAILURE, "Failed to load_directory().");
		}

		// update DOT_DOT reclen
		current[DOT_DOT].reclen--;

		// write back to disk
		int read;
		if ((read =
				 write_data(current[DOT].start_cluster, current, INVALID_WORD)),
			read < 0) {
			ERR(MFS_FAILURE, "Failed to write_data().");
		}
		destroy_dirvec(&current);
		idx++;
	}

	return MFS_SUCCESS;
}

int fs_mkdir(const char *pathname, mode_t mode) {
	// we've had to implement mode, so we're accounting for the possibility of
	// uid and gid in the future. currently they're unimplemented and we just
	// set to 0 for root
	uid_t uid = 0;
	gid_t gid = 0;

	// parse path through FAT dirents.
	PathInfo *path_info;
	DPRINT("PARSE_PATH_CHECK entered.");
	PARSE_PATH_CHECK(pathname, path_info, MFS_FAILURE);
	DPRINT("PARSE_PATH_CHECK exited.");

	DPRINT("PathInfo check entered");
	if (path_info->last_element == NULL) {
		destroy_path_info(&path_info);
		WARN(MFS_FAILURE, "Attempted mkdir root.");
	}

	if ((path_info)->index != MFS_NOT_FOUND) {
		destroy_path_info(&path_info);
		INFO(MFS_FAILURE, "Directory already exists.");
	}
	DPRINT("PathInfo check exited");

	const char *name = path_info->last_element;
	DPRINT("last_element: \"%s\".", name);

	// get freespace:
	// new directory entry size on disk is the size of a cluster by default
	ull_t size = NEW_DIRENT_SIZE(vcb);
	DPRINT("Directory vector size: %llu.", size);
	Chunk *chunk = free_alloc(&size, NULL);
	// XXX This allocation is getting leaked somewhere
	if (chunk == NULL) {
		destroy_path_info(&path_info);
		ERR(MFS_FAILURE, "free_alloc failed.");
	}
#ifdef DEBUG
	DPRINT("Chunk size: %d", chunk->size);

	DPRINT("Inspect clusters: Begin.");
	int clusters_size = chunk->size / size;
	for (int i = 0; i < clusters_size; i++) {
		DPRINT("clusters[%d]: %d", i, chunk->clusters[i]);
	}
	DPRINT("Inspect clusters: End.");
#endif

	// setup context:
	Context ctx;
	// clusters[0] is start cluster of this directory.
	ctx.cluster = chunk->clusters[0];
	DPRINT("ctx.cluster: %d", ctx.cluster);
	ctx.data = (void *)name;
	ctx.clusters = INVALID_WORD;

	// make the directory:
	// parent directory entry will always be the dot (self) entry of parent
	// directory vector
	DPRINT("DIRENT_PER_CLUSTER: %zu.", DIRENT_PER_CLUSTER(vcb));
	DPRINT("path_info->parent_dir[DOT].reclen: %d.",
		   path_info->parent_dir[DOT].reclen);
	DIRENT *cdirvec =
		createdir(&ctx, &path_info->parent_dir[DOT], mode, uid, gid, size);

	if (cdirvec == NULL) {
		free_release(chunk->clusters[0]);
		destroy_chunk(&chunk);
		destroy_path_info(&path_info);
		ERR(MFS_FAILURE, "createdir failed");
	}

	// debug:
	DPRINT("cdirvec reclen: %d.", cdirvec[DOT].reclen);
	DPRINT("cdirvec size: %d.", cdirvec[DOT].filesize);
	DPRINT("cdirvec dot: \"%c\".", cdirvec[DOT].filename[0]);
	DPRINT("cdirvec dot dot: \"%c%c\".", cdirvec[DOT_DOT].filename[0],
		   cdirvec[DOT_DOT].filename[1]);
	assert(cdirvec[CREATEDIR_SIZE].filename[0] == (BYTE)DIR_TERMINATE);
	DPRINT("chunk->size: %d.", chunk->size);
	DPRINT("cdirvec[DOT].filesize: %d.", cdirvec[DOT].filesize);

	// commit freespace:
	// new directory has 3 directory entries: dot, dot dot, and
	// DIR_TERMINATE.
	if (chunk->size < cdirvec[DOT].filesize) { // guard
		DPRINT("FAILED size is equal to filesize");
		free_release(chunk->clusters[0]);
		destroy_chunk(&chunk);
		destroy_path_info(&path_info);
		ERR(MFS_FAILURE,
			"Freespace allocated does not match size of directory.");
	}
	DPRINT("chunk->size: %d", chunk->size);
	DPRINT("filesize: %d", cdirvec[DOT].filesize);
	memcpy(chunk->buf, cdirvec, cdirvec[DOT].filesize);

	if (free_commit(&chunk) != MFS_SUCCESS) {
		destroy_path_info(&path_info);
		ERR(MFS_FAILURE, "free_commit failed");
	}
	DRESERVED(vcb, fat);

	// 	// attach to parent:
	// 	// needs child's dot entry
	// 	int idx;
	// 	int valid;
	// 	if ((idx = dir_append(&path_info->parent_dir, cdirvec[DOT], name,
	// &valid)), 		idx < 0) {
	// 		// XXX This is a very FATAL error, because we now have a detached
	// child. 		DPRINT("FAILED dir_append with <0 error code");
	// ERR(idx, "dir_append failed");
	// 	}

	// 	destroy_path_info(&path_info);
	// 	destroy_dirvec(&cdirvec);

	// 	DPRINT("Success.");

	// 	// return success
	// 	return MFS_SUCCESS;
	// }
	int idx, valid;
	int ret;

	if ((idx = dir_append(&path_info->parent_dir, cdirvec[DOT], name, &valid)) <
		0) {
		DPRINT("FAILED dir_append with <0 error code");
		ret = idx;
		goto cleanup;
	}

	// if reach here mkdir passed
	ret = MFS_SUCCESS;

cleanup:
	if (path_info)
		destroy_path_info(&path_info);
	if (cdirvec)
		destroy_dirvec(&cdirvec);

	if (chunk) {
		free_release(chunk->clusters[0]);
		destroy_chunk(&chunk);
	}

	if (ret == MFS_SUCCESS) {
		DPRINT("mkdir succeeded");
	} else {
		DPRINT("mkdir failed");
	}
	return ret;
}

int fs_rmdir(const char *pathname) { return rmdir_impl(pathname, 1); }

int fs_delete(char *filename) {
	PathInfo *path_info;
	DPRINT("PARSE_PATH_CHECK entered");
	PARSE_PATH_CHECK(filename, path_info, MFS_FAILURE);
	DPRINT("PARSE_PATH_CHECK exited");

	DPRINT("PathInfo check entered");

	if (path_info->last_element == NULL) {
		destroy_path_info(&path_info);
		WARN(MFS_FAILURE, "Cannot delete root directory");
	}

	if (path_info->index == MFS_NOT_FOUND) {
		destroy_path_info(&path_info);
		INFO(MFS_FAILURE, "File not found");
	}
	DPRINT("PathInfo check exited");

	DIRENT *parent_dir = path_info->parent_dir;
	int file_index = path_info->index;
	DPRINT("File to delete: %s", path_info->last_element);
	DPRINT("File index in parent: %d", file_index);

	DPRINT("File check entered");
	if (is_directory(&parent_dir[file_index])) {
		destroy_path_info(&path_info);
		INFO(
			MFS_FAILURE,
			"Cannot delete a directory using fs_delete - use fs_rmdir instead");
	}
	DPRINT("File check exited");

	DPRINT("Freeing FAT chain for file");
	WORD start_cluster = parent_dir[file_index].start_cluster;
	int result = free_release(start_cluster);
	if (result != MFS_SUCCESS) {
		destroy_path_info(&path_info);
		ERR(MFS_FAILURE, "Failed to release file clusters");
	}
	DPRINT("FAT chain freed successfully");

	DPRINT("Marking file entry as unused");
	parent_dir[file_index].filename[0] = DIR_UNUSED;

	DPRINT("Writing updated parent directory to disk");
	WORD parent_start_cluster = parent_dir[DOT].start_cluster;
	DPRINT("Parent start cluster: %d", parent_start_cluster);
	if (write_data(parent_start_cluster, parent_dir, INVALID_WORD) !=
		MFS_SUCCESS) {
		destroy_path_info(&path_info);
		return MFS_FAILURE;
	}
	DPRINT("Parent directory updated on disk");

	DPRINT("Cleanup");
	destroy_path_info(&path_info);

	DPRINT("Delete Success");
	return MFS_SUCCESS;
}

int fs_isFile(char *filename) {
	// Defined in terms of fs_isDir - fs_isDir is responsible for
	// error-checking.
	return !fs_isDir(filename);
}

int fs_isDir(char *pathname) {
	if (pathname == NULL) {
		return 0;
	}

	// this gets us to the parent directory
	PathInfo *path_info;
	PARSE_PATH_CHECK(pathname, path_info, 0);

	DIRENT *dirvec = path_info->parent_dir;
	const char *name = path_info->last_element;

	if (path_info->last_element == NULL) {
		destroy_path_info(&path_info);
		return 1; // is root
	}

	if (path_info->index == MFS_NOT_FOUND) {
		destroy_path_info(&path_info);
		INFO(0, "Directory entry not found.");
	}

	// check if a directory/file with this name exists.
	int idx;
	if ((idx = find_in_directory(dirvec, name)), idx <= 0) {
		destroy_path_info(&path_info);
		INFO(0, "Directory entry not found.");
	}

	int code = is_directory(&dirvec[idx]);
	destroy_path_info(&path_info);

	return code;
}

char *fs_getcwd(char *pathname, size_t size) {
	if (pathname == NULL) {
		INFO(NULL, "Caller's pathname is NULL.");
	}

	if (size < 1) {
		INFO(NULL, "Invalid size.");
	}

	if (cwdstr == NULL) {
		ERR(NULL, "Bad cwd.");
	}

	if (size < strlen(cwdstr)) {
		ERR(NULL, "fs_getcwd: user's buf size is less than cwd size.");
	}

	DPRINT("Caller's pathname (MAY BE A FRESH malloc(3)): %s.", pathname);
	DPRINT("size: %zu.", size);
	DPRINT("cwdstr: %s.", cwdstr);
	DPRINT("cwdstr len: %zu.", strlen(cwdstr));

	// xxx is this handling NULL-terminator correctly?
	strncpy(pathname, cwdstr, size);
	return pathname;
}

char *fs_cleancwd(char *pathname, size_t size) {
	// or... const char*fs_cleancwd(const char *pathname, size_t size)
	// if were handing back pointer we dont want touched
	//  ensure we received a non-null pathname
	if (pathname == NULL) {
		ERR(NULL, "fs_cleancwd received a NULL pathname.");
	}

	DPRINT("Entered fs_cleancwd with path: \"%s\", size: %zu.", pathname, size);

	// check for root, ., or .. being passed in
	if ((size == 1 &&
		 (strcmp(pathname, "/") == 0 || strcmp(pathname, ".") == 0)) ||
		(size == 2 && strcmp(pathname, "..") == 0)) {
		DPRINT("Received \"/\", \".\", or \"..\".");
		// already clean, dont change
		char *result = strdup(pathname);
		DPRINT("normalized path = \"%s\"", result);
		free(result);
		return pathname;
	}

	// create a stack copy of pathname
	char *path_copy = alloca(strlen(pathname) + 1);
	if (path_copy == NULL) {
		ERR(NULL, "Failed to alloca path_copy.");
	}

	strcpy(path_copy, pathname);
	if (strcmp(path_copy, pathname) != 0) {
		DPRINT("Pathname: \"%s\", path_copy: \"%s\".", pathname, path_copy);
		ERR(NULL, "Failed to copy path.");
	}

	char *saveptr;
	char *tok = strtok_r(path_copy, "/", &saveptr);
	char **dirs = alloca(size * sizeof(char *));
	DPRINT("alloca size: %zu", size);
	if (dirs == NULL) {
		ERR(NULL, "Failed to alloca dirs.");
	}

	DPRINT("Start splitting pathname...");
	int dirs_idx = 0;
	// split the directories into vector
	while (tok != NULL) {
		DPRINT("Current token: \"%s\".", tok);
		DPRINT("Current dirs_idx: %d.", dirs_idx);
		dirs[dirs_idx++] = tok;
		tok = strtok_r(NULL, "/", &saveptr);
		DPRINT("dirs[%d]: \"%s\".", dirs_idx - 1, dirs[dirs_idx - 1]);
	}
	DPRINT("Finished splitting pathname. dirs_idx: %d.", dirs_idx);

	// parse vector with stack to generate clean pathname
	int idx = 0;
	int n = 0; // position in stack
	char **stk = alloca(size * sizeof(char *));
	DPRINT("Start creating stack...");
	while (idx < dirs_idx) {
		DPRINT("Current directory: \"%s\".", dirs[idx]);
		// if it's .., move up a dir
		if (strncmp(dirs[idx], "..", 2) == 0) {
			// make sure we don't go negative
			if (n > 0) {
				--n;
			}
		} else if (strncmp(dirs[idx], ".", 1) == 0) {
			// if it's ., same dir, do nothing
		} else {
			DPRINT("Adding \"%s\" to the stack.", dirs[idx]);
			// otherwise, we have a valid directory name
			stk[n++] = dirs[idx];
			DPRINT("stk[%d]: %s.", n - 1, stk[n - 1]);
		}

		// always continue parsing vector regardless of condition above
		++idx;
	}

	// if our resultant string is /, ., or .., skip needless iterations
	// if we were root, n should be 0. We tokenize off `/`, so it never
	// gets put into our stack.
	if (n == 0) {
		char *result = malloc(2);
		strcpy(result, "/");
		result[1] = '\0';
		DPRINT("Real string was \"/\".");
		return result;
	}

	if (n == 1 && (strcmp(stk[0], ".") == 0 || strcmp(stk[0], "..") == 0)) {
		char *result = malloc(strlen(stk[0]) + 1);
		strcpy(result, stk[0]);
		DPRINT("Real string was \"/\", \".\", or \"..\". Returning \"%s\".",
			   result);
		return result;
	}

	// ##### START BUILDING CLEAN STRING
	// get total len of cleaned string
	// XXX make this last half of the function its own function?
	idx = 0;
	int len = 0;
	DPRINT("Stack size: %d.", n);
	DPRINT("Start building clean string...");
	// for every directory, we need to know its length for building the result
	// string.
	while (idx < n) {
		DPRINT("Current dir: \"%s\".", stk[idx]);
		DPRINT("Current idx: %d.", idx);
		len += strlen(stk[idx++]);
	}
	DPRINT("cleancwd len (without slashes): %d.", len);

	// need to account for adding "/" in between each directory! (n)
	// len of all dirs combined + the amount of slashes + null terminate
	int clean_size = len + (n + 1) + 1;
	DPRINT("cleancwd len (with slashes): %d.", clean_size);
	char *result = malloc(clean_size);
	if (result == NULL) {
		ERR(NULL, "fs_cleancwd: failed to malloc result.");
	}

	idx = 0;
	char *ptr = result; // keep track of concatenation
	int curr_dir_len = 0;
	while (idx < n) {
		memcpy(ptr, "/", 1);
		++ptr;
		curr_dir_len = strlen(stk[idx]);
		DPRINT("Current dir len: %d.", curr_dir_len);
		DPRINT("Current dir: %s.", stk[idx]);
		memcpy(ptr, stk[idx], curr_dir_len);
		ptr += curr_dir_len;
		++idx;
	}
	// make sure to null terminate!
	memcpy(ptr, "/\0", 2);
	DPRINT("Final result: \"%s\".", result);

	return result;
}

int fs_setcwd(char *pathname) {
	PathInfo *path_info;
	PARSE_PATH_CHECK(pathname, path_info, MFS_FAILURE);

	DPRINT("PathInfo check entered");
	// set cwd as root - simply free the old cwd (make sure it's not already
	// root!) and have cwd point torward root.
	if (path_info->last_element == NULL) {
		if (cwd != rootfs) {
			destroy_path_info(&path_info);

			DPRINT("cwd[DOT].filename: %s", cwd[DOT].filename);
			DPRINT("cwd[DOT].start_cluster: %d", cwd[DOT].start_cluster);
			DPRINT("cwd[DOT].filesize: %d", cwd[DOT].filesize);
			write_data(cwd[DOT].start_cluster, cwd, INVALID_WORD);
			destroy_dirvec(&cwd);

			if (cwdstr != NULL) {
				free(cwdstr); // free previous cwdstr
			}

			// init_cwd will reinitialize cwd to rootfs
			return init_cwd();
		}
		// else: cwd is already root - do nothing
	}

	if (path_info->index == MFS_NOT_FOUND) {
		destroy_path_info(&path_info);
		DPRINT("MFS_NOT_FOUND");
		INFO(MFS_FAILURE, "Directory not found");
	}

	const char *name = path_info->last_element;
	DPRINT("last_element: %s", name);
	int idx = path_info->index;
	DPRINT("index: %d", idx);

	DPRINT("is_directory: Entered");
	// can't set cwd to a file
	// xxx is this already done in a different callstack? in parse_path?
	if (!is_directory(&path_info->parent_dir[idx])) {
		destroy_path_info(&path_info);
		INFO(MFS_FAILURE, "Attempt to set current working directory as file");
	}
	DPRINT("is_directory: Exited");

	// load the expected cwd directory first, so we don't lose our old cwd if
	// there was an error (that could leave cwd in an unexpected invalid state)
	DPRINT("load_directory: Entered");
	DIRENT *cdirvec = load_directory(&path_info->parent_dir[idx]);
	if (cdirvec == NULL) {
		destroy_path_info(&path_info);
		ERR(MFS_FAILURE, "load_directory failed");
	}
	DPRINT("load_directory: Exited");

	destroy_path_info(&path_info);

	// write and unload the last cwd (only if not rootfs)
	if (cwd != rootfs) {
		DPRINT("cwd start_cluster: %d", cwd[DOT].start_cluster);
		DPRINT("cwd filesize: %d", cwd[DOT].filesize);
		write_data(cwd[DOT].start_cluster, cwd, INVALID_WORD);
		destroy_dirvec(&cwd);
	}

	// change cwd to point to our newly loaded directory.
	// NOTE: We allocate with load_directory here. We free later either (1) when
	// we set cwd again or (2) when we exit the filesystem.
	cwd = cdirvec;

	DPRINT("cwd[DOT].start_cluster: %d", cwd[DOT].start_cluster);

	// set the cwdstr
	DPRINT("set cwdstr: Entered");
	if (cwdstr != NULL) {
		free(cwdstr); // free previous cwdstr
	}
	size_t size = strlen(pathname);
	cwdstr = fs_cleancwd(pathname, size);
	if (cwdstr == NULL) {
		ERR(MFS_FAILURE, "fs_setcwd failed");
	}
	DPRINT("cwdstr: %s", cwdstr);
	DPRINT("set cwdstr: Exited");

	return MFS_SUCCESS;
}

fdDir *fs_opendir(const char *pathname) {
	fdDir *fddir = malloc(sizeof(fdDir)); // xxx size?
	if (fddir == NULL) {
		ERR(NULL, "malloc failed");
	}

	// We always allocate fs_diriteminfo and populate with the dot entry (entry
	// position 0) to start.
	struct fs_diriteminfo *diriteminfo =
		malloc(sizeof(fs_diriteminfo)); // xxx size?
	if (diriteminfo == NULL) {
		ERR(NULL, "malloc failed");
	}

	PathInfo *path_info;
	PARSE_PATH_CHECK(pathname, path_info, NULL);

	const char *name = path_info->last_element;
	DPRINT("path_info->last_element: \"%s\".", name);

	// handle when we are rootfs; else, assign normally
	// XXX handle cwd
	if (path_info->parent_dir != NULL && path_info->last_element == NULL) {
		DPRINT("fs_opendir() called on root.");
		fddir->dirEntryPosition = 0; // we always start at 0
		fddir->directory = rootfs;
		fddir->d_reclen = rootfs->reclen;

		diriteminfo->d_reclen = rootfs->reclen;
		diriteminfo->d_name[0] = '/';
	} else {
		// check if a directory/file with this name exists.
		int idx;
		if ((idx = find_in_directory(path_info->parent_dir, name)), idx <= 0) {
			DPRINT("Dir entry not found.");
			INFO(NULL, "Directory entry not found");
		}
		DPRINT("child's idx: %d.", idx);

		// can't opendir a file.
		if (!is_directory(&path_info->parent_dir[idx])) {
			INFO(NULL, "Attempt to opendir a file");
		}

		DIRENT *cdirvec = load_directory(&path_info->parent_dir[idx]);
		DPRINT("cdirvec[0] name: \"%us\".", cdirvec[0].filename[0]);
		if (cdirvec == NULL) {
			ERR(NULL, "load_directory failed");
		}

		fddir->d_reclen = cdirvec[0].reclen;
		fddir->dirEntryPosition = 0; // we always start at 0
		fddir->directory = cdirvec;

		diriteminfo->d_reclen = cdirvec[0].reclen;

		// + 1 so strncpy will null terminate it
		int namelen = (sizeof(path_info->parent_dir[idx].filename) /
					   sizeof(path_info->parent_dir[idx].filename[0]));
		DPRINT("pdirvec[%d].filename: \"%c\".", idx,
			   path_info->parent_dir[idx].filename[0]);
		strncpy(diriteminfo->d_name,
				(char *)path_info->parent_dir[idx].filename, namelen);
		DPRINT("diriteminfo->d_name: \"%s\".", diriteminfo->d_name);

		fddir->di = diriteminfo;
	}

	// opendir will only ever open a DIR and we've already checked that it's
	// not a file by this point
	BYTE attr = DIR_ATTR;
	diriteminfo->attr = attr;

	fddir->di = diriteminfo;

	// cleanup parent now that child is loaded in memory
	destroy_path_info(&path_info);
	if (path_info != NULL) {
		DPRINT("Failed to destroy_path_info.");
		ERR(NULL, "Failed to destroy_path_info.");
	}

	return fddir;
}

fs_diriteminfo *fs_readdir(fdDir *dirp) {
	if (dirp == NULL) {
		INFO(NULL, "fdDir is NULL");
	}

	// Set up internal variables for searching for the next used directory
	unsigned short pos = dirp->dirEntryPosition + 1; // start at the next index
	DIRENT *dirvec = dirp->directory;
	assert(dirp->directory != NULL);
	unsigned short reclen = dirp->d_reclen;

#ifdef DEBUG
	DPRINT("pos (START): %d", pos);
	DPRINT("reclen: %d.", reclen);

	if (dirp->directory == rootfs) {
		DPRINT("dirp->directory is rootfs");
	}
	if (dirp->directory == cwd) {
		DPRINT("dirp->directory is cwd");
	}
#endif
	// reclen is inaccurate, because it's only the record length of the
	// directory as we present to the client. Our actual "length" of the
	// directory is the amount of entries before DIR_TERMINATE. Then we add +1
	// for DIR_TERMINATE as we do for reclen (i.e., we don't initially include
	// it in our length).
	int dirlen = find_term(dirp->directory);

	// very bad state at this point - we should have validated already
	assert(dirlen != MFS_NOT_FOUND);

	// increment dirlen so that DIR_TERM is inclusive for our iteration.
	dirlen++;

	// Starting from it's current position, iterate until we find a
	// used directory. Set pos to that.
	// Recall: DIR_TERMINATE is at `reclen + 1`, so we need to iterate until
	// `reclen + 1` to properly find DIR_TERMINATE and exit. Our reclen is the
	// record length of the directory to the user - doesn't include our
	// terminator entry. We apply this same logic with dirlen above.
	while (pos < dirlen) {
		DPRINT("current pos: %d.", pos);
		// grab the first byte of the filename. This is all we need, we do not
		// care what the actual name is.
		BYTE first_byte = (BYTE)dirvec[pos].filename[0];
		DPRINT("first_byte: %d", first_byte);

		if (first_byte == (BYTE)DIR_TERMINATE) {
			DPRINT("Found DIR_TERMINATE: %d", (BYTE)DIR_TERMINATE);
			return NULL; // end of directory vector
		}
		if (first_byte != (BYTE)DIR_UNUSED) {
			DPRINT("Found DIR_UNUSED: %d", (BYTE)DIR_UNUSED);
			break; // found a used directory
		}

		// did not find a used directory or DIR_TERMINATE, so increment
		// position in vector and continue looking
		pos++;
		DPRINT("pos (AFTER iteration): %d", pos);
	}

	DPRINT("pos (AFTER): %d", pos);

	// Update the passed in fdDir.
	dirp->dirEntryPosition = pos; // set to new directory entry position
	dirp->di->d_reclen = dirvec[pos].reclen;
	dirp->di->attr = (unsigned char)(dirvec[pos].attr);
	DPRINT("dirvec[pos].filename: \"%s\".", dirvec[pos].filename);
	strcpy(dirp->di->d_name, (const char *)(dirvec[pos].filename));

	return dirp->di;
}

int fs_closedir(fdDir *dirp) {
	if (dirp == NULL) {
		INFO(MFS_FAILURE, "fdDir is NULL");
	}

	int err = 0;
	if (dirp->directory == NULL || dirp->di == NULL) {
		err = 1;
	}

	if (dirp->directory != rootfs && dirp->directory != cwd) {
		destroy_dirvec(&dirp->directory);
	}

	free(dirp->di);
	dirp->di = NULL;
	free(dirp);
	dirp = NULL;

	if (err > 0) {
		ERR(MFS_FAILURE, "Bad fdDir");
	}

	return MFS_SUCCESS;
}

int fs_stat(const char *path, struct fs_stat *buf) {
	PathInfo *path_info;
	PARSE_PATH_CHECK(path, path_info, MFS_FAILURE);

	const char *name = path_info->last_element;

	// check if a directory/file with this name exists.
	int idx;
	if ((idx = find_in_directory(path_info->parent_dir, name)), idx <= 0) {
		INFO(MFS_FAILURE, "Directory entry not found");
	}

	buf->st_size = path_info->parent_dir[idx].filesize;

	buf->st_blksize = vcb->bytes_per_sector;
	buf->st_blocks = vcb->total_clusters * vcb->sectors_per_cluster;

	buf->st_accesstime = fat_time_to_time(path_info->parent_dir[idx].atime,
										  path_info->parent_dir[idx].adate);
	buf->st_modtime = fat_time_to_time(path_info->parent_dir[idx].wtime,
									   path_info->parent_dir[idx].wtime);
	buf->st_createtime = fat_time_to_time(path_info->parent_dir[idx].ctime,
										  path_info->parent_dir[idx].ctime);

	// cleanup:
	destroy_path_info(&path_info);

	return MFS_SUCCESS;
}

int fh_create(DIRENT *dirent, ull_t size) {
	DPRINT("BEGIN: Precondition check");

	// guard against bad state
	if (dirent == NULL) {
		ERR(MFS_FAILURE, "Directory entry is NULL");
	}

	// we expect an intialized, but NOT allocated file. We guard if
	// start_cluster and filesize is already allocated.
	if (dirent->start_cluster != INVALID_WORD) {
		DPRINT("File already has start cluster");
		WARN(MFS_FAILURE, "File already has start cluster");
	}

	// only directories have a record length
	if (dirent->reclen != INVALID_WORD) {
		DPRINT("File has record length, but is not a directory");
		WARN(MFS_FAILURE, "File has record length, but is not a directory");
	}

	// filesize should be 0 (we expect it to be touched, but not created).
	if (dirent->filesize != 0) {
		DPRINT("File already has filesize: %d", dirent->filesize);
		WARN(MFS_FAILURE, "File already has filesize");
	}

	// if size is 0, do nothing
	if (size == 0) {
		// no-op, caller wanted size 0
		DPRINT("Size was 0.");
		return MFS_SUCCESS;
	}

	DPRINT("END: Precondition check");

	// get a disk chunk from freespace and confirm it's good
	Chunk *chunk = free_alloc(&size, NULL);
	// XXX This allocation is getting leaked somewhere
	if (chunk == NULL) {
		DPRINT("Chunk failed to alloc.");
		ERR(MFS_FAILURE, "free_alloc failed");
	}

	DWORD size_dword = DOWNCAST(size, DWORD);
	if (size_dword == INVALID_WORD) {
		free_release(chunk->clusters[0]);
		destroy_chunk(&chunk);
		ERR(MFS_FAILURE, "DOWNCAST failed");
	}

	// downcast to our DIRENT's filesize type and confirm successful downcast
	DWORD chunk_size_dword = DOWNCAST(chunk->size, DWORD);
	if (chunk_size_dword == INVALID_WORD) {
		// free RESERVED_CLUSTERs allocated by the Chunk.
		DPRINT("DOWNCAST failed.");
		free_release(chunk->clusters[0]);
		destroy_chunk(&chunk);
		ERR(MFS_FAILURE, "DOWNCAST failed");
	}

	// Adjust size of file if we don't have enough size on disk.
	if (chunk_size_dword < size_dword) {
		size_dword = chunk_size_dword;
	}

	// start cluster from allocated chunk
	dirent->start_cluster = chunk->clusters[0];
	DPRINT("start_cluster: %d", dirent->start_cluster);

	// assign safely downcasted (and error guarded size)
	dirent->filesize = size_dword;

	// just commit the Chunk immediately. This will zero out the disk (if there
	// was residual data) and we can return the return code of free_commit -
	// that is the our success/failure condition now. We never assumed ownership
	// of the dirent pointer so we have no more resources that we have ownership
	// over (and need to handle).
	return free_commit(&chunk);
}

int fh_touch(PathInfo *path_info) {
	// extract name from path_info, so we can just use a local name
	const char *name = (const char *)path_info->last_element;

	/*
	 * @brief File mode, uid, and gid from Linux:
	 * $ touch myfh
	 * $ stat -c %f myfh
	 * 81a4
	 *
	 * NOTE: Except we don't use the top bit (e.g., `8`) for our isDir/isFile;
	 * we use our attr BYTE.
	 */
	mode_t mode = 0x81a4;
	uid_t uid = 0;
	gid_t gid = 0;

	/**
	 * @brief For file:
	 * 	attr is 0 (NOT DIR_ATTR like directory)
	 * 	reclen is INVALID_WORD (only used for directory reclen)
	 * 	cluster is INVALID_WORD initially (to be initialized by fh_create)
	 * 	size is 0 initially (to be initialized by fh_create)
	 */
	DIRENT cdirent =
		mkdirent(name, INVALID_WORD, mode, uid, gid, 0, INVALID_WORD, 0);

	// xxx this check might be too aggressive and cover OK cases too.
	if (cdirent.filename[0] == (BYTE)DIR_TERMINATE) {
		ERR(MFS_FAILURE, "mkdirent failed");
	}

	// append to the parent's directory vector and handle error if failure
	int valid;
	int idx;
	if ((idx = dir_append(&path_info->parent_dir, cdirent, name, &valid)),
		idx < 0) {
		ERR(idx, "dir_append failed");
	}

	// xxx handle if index is below CREATEDIR_SIZE (we should not be indexing
	// dot and dot dot for a dir_append!).

	// return the error code of dir_append higher up the call stack, because
	// that's the failure point we'll have here.
	return idx;
}

int fh_trunc(DIRENT *de) {
	// guard against invalid state
	if (de == NULL) {
		INFO(MFS_FAILURE, "Attempted truncate on a NULL file handle");
	}
	if (de->attr == (BYTE)DIR_ATTR) {
		INFO(MFS_FAILURE, "Attempted truncate on a directory");
	}

	// check if file handle is already truncated (only touched).
	if (de->start_cluster == INVALID_WORD) {
		// filesize should always be 0 if only touched
		assert(de->filesize == 0);

		return MFS_SUCCESS; // do nothing - already only touched
	}

	// get the start cluster of the chain
	WORD chain = de->start_cluster;

	// free the chain and propagate error if failure
	int ret;
	if ((ret = free_release(chain)), ret != MFS_SUCCESS) {
		if (ret < 0) {
			// error code failure, but no release
			ERR(ret, "free_release failed");
		}
		// partial chain release failure - VERY FATAL (CAN LEAD TO CORRUPTION)
		ERR(ret, "Partial free_release fail");
	}

	// reset to touched state
	de->start_cluster = INVALID_WORD;
	de->filesize = 0;

	return MFS_SUCCESS;
}

PathInfo *fh_path_info(const char *fname, int flags) {
	// clamp flags into our low-level type, or error out if caller provided
	// invalid flags for our API.
	if (flags < 0) {
		ERR(NULL, "Unsupported flags (negative: underflow)");
	}

	if ((DWORD)flags > (DWORD)MAX_DWORD) {
		ERR(NULL, "Unsupported flags (too large: overflow)");
	}

	DFLAGS(flags);
	DPRINT("O_CREAT: %d", O_CREAT);

	PathInfo *path_info;
	PARSE_PATH_CHECK(fname, path_info, NULL);

	DPRINT("path_info->index (BEFORE): %d", path_info->index);

	const char *name = path_info->last_element;

	// check if a directory/file with this name exists.
	int idx;
	if ((idx = find_in_directory(path_info->parent_dir, name)), idx <= 0) {
		DPRINT("find_in_directory idx (BEFORE): %d", idx);

		// file/directory not found:
		if ((flags & O_CREAT) == 0) {
			// only create new file if O_CREAT specifiea
			DPRINT("O_CREAT not specified");
			destroy_path_info(&path_info);
			INFO(NULL, "Directory entry not found and O_CREAT not specified");
		}

		// create file and reset idx to newly created file, or fail if failure
		if ((idx = fh_touch(path_info)), idx < 0) {
			DPRINT("fh_touch failed: %d", idx);
			destroy_path_info(&path_info);
			ERR(NULL, "fh_create failed");
		}
	}

#ifdef DEBUG
	int new_idx = find_in_directory(path_info->parent_dir, name);
	DPRINT("find_in_directory idx (AFTER): %d", new_idx);
	assert(new_idx == idx);

	if (path_info->parent_dir == rootfs) {
		DPRINT("path_info->parent_dir is rootfs");
	}
	if (path_info->parent_dir == cwd) {
		DPRINT("path_info->parent_dir is cwd");
	}
#endif

	DPRINT("idx: %d", idx);

	// If we've reached then point, then index can be in two states:
	// 	(1) The index in PathInfo is the same index as we have locally, because
	// 	the file already existed.
	// 	(2) The index in PathInfo is NOT the same index as we have locally,
	// 	because we touched a previously not found file with O_CREAT, and now
	// 	have that new index.
	// In either case, we coalesce our state and set PathInfo's index to be the
	// same as our local index, so that our global state (PathInfo) matches our
	// local changes state.
	path_info->index = idx;
	DPRINT("path_info->index (AFTER): %d", path_info->index);

	// Can't GetFileInfo a directory.
	// NOTE: previous check will always pass is_directory if we created a file.
	if (is_directory(&path_info->parent_dir[idx])) {
		destroy_path_info(&path_info);
		INFO(NULL, "Attempt to GetFileInfo a directory");
	}

	DWORD flags_dword = DOWNCAST(flags, DWORD);
	if (flags_dword == INVALID_DWORD) {
		destroy_path_info(&path_info);
		ERR(NULL, "Unsupported flags (too large)");
	}
	DPRINT("Flags after DOWNCAST: %u", flags_dword);
	DFLAGS(flags_dword);

	// XXX We need to be really careful here, because we might want an
	// abstraction layer between b_io's flags and our stored flags in this
	// file's directory entry.
	// XXX We might not want to set this at all. b_io should probably handle its
	// flags instance.
	// path_info->parent_dir[idx].flags |= flags;
	// DFLAGS(path_info->parent_dir[idx].flags);

	return path_info;
}
