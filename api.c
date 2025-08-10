/**************************************************************
* GitHub-Name:: code-Wolfe, cheeto2003, agge3, kpowkitty
* Project:: Basic File System
*
* File:: api.c
*
* Description:: Implementation of core file system API
* functions.
*
**************************************************************/

#include "api.h"
#include "fat.h"
#include "macros.h"
#include "rootfs.h"
#include "types.h"
#include "util.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <inttypes.h>
// for portability

WORD next_cluster(WORD current) {
	if (current >= vcb->total_clusters) {
		WARN(INVALID_WORD, "Attempted FAT index from out of range cluster.");
	}
	if (current == FREE_CLUSTER) {
		WARN(INVALID_WORD, "Attempted FAT index from free cluster.");
	}
	if (current == BAD_SECTOR) {
		WARN(INVALID_WORD, "Attempted FAT index from bad sector.");
	}
	if (current >= END_OF_FILE) {
		WARN(INVALID_WORD, "Attempted FAT index from EOF.");
	}

	// XXX FAT is in memory.
	// if (read_fat() != MFS_SUCCESS) {
	//	return INVALID_WORD;
	//}

	// DPRINT("fat pointer: %p", (void *)fat);
	// DDUMP(fat, vcb->sectors_per_fat * vcb->bytes_per_sector, "fat");
	DPRINT("Current cluster: %d", current);
	DPRINT("Next cluster: %d", fat[current]);

	// Return the FAT table entry for this cluster, which indicates the next
	// cluster in the chain (or a special value like END_OF_FILE if this is the
	// last cluster)
	return fat[current];
}

int traverse_fat(int (*f)(Context *), Context *ctx) {
	if (ctx->cluster == INVALID_WORD) {
		WARN(MFS_FAILURE, "Attempted FAT index from invalid cluster.");
	}
	if (ctx->cluster == FREE_CLUSTER) {
		WARN(MFS_FAILURE, "Attempted FAT index from free cluster.");
	}
	if (ctx->cluster == BAD_SECTOR) {
		WARN(MFS_FAILURE, "Attempted FAT index from bad sector.");
	}
	if (ctx->cluster >= END_OF_FILE) {
		WARN(MFS_FAILURE, "Attempted FAT index from EOF.");
	}

	WORD cluster = ctx->cluster;
	WORD clusters = ctx->clusters;
	WORD count = 0;

	// in case we have a 0 cluster traversal, we initialize end (what the caller
	// will receive as where we stop in Context), as the starting cluster we
	// received. If we start at cluster and traverse 0 clusters, then we end at
	// cluster.
	WORD end = ctx->cluster;

	// (1) count should be incremented AFTER we find out we're not on a reserved
	// 	   cluster, because we don't count reserved clusters (they're end of
	// 	   chain markers and not actual clusters).
	// (2) Postfix on count is correct, because we want to count inclusive. For
	// 	   example, if count is 0 and we want to read 1: We read that 1, iterate
	// 	   again and invalidate the condition, then return 1.
	while (cluster != INVALID_WORD && cluster != FREE_CLUSTER &&
		   cluster != RESERVED_CLUSTER && cluster != BAD_SECTOR &&
		   cluster < END_OF_FILE && count < clusters) {
		// DPRINT("INVALID_WORD: %d", INVALID_WORD);
		// DPRINT("FREE_CLUSTER: %d", FREE_CLUSTER);
		// DPRINT("END_OF_FILE: %d", END_OF_FILE);
		DPRINT("cluster: %d", cluster);
		DPRINT("value: %d", fat[cluster]);

		// Increment count because we've officially entered our traversal
		// operation, so we have a valid count increment.
		count++;

		// Save end for caller
		end = cluster;

		if (f != NULL) {
			int ret;
			// DPRINT("Callback: Entered");
			if ((ret = f(ctx)), ret < 0) { // callback
				return ret;				   // returns all error codes
			}
			// DPRINT("Callback: Exited");
		}

		cluster = next_cluster(cluster);
		// DPRINT("next cluster: %d", cluster);
		ctx->cluster = cluster;
	}

	// End is right before we broke out of the loop (it points to END_OF_FILE).
	// Store it in cluster for caller.
	ctx->cluster = end;

	return count;
}

int read_cluster(WORD cluster, void *buf) {
	if (buf == NULL) {
		INFO(MFS_FAILURE, "Attempted read to NULL buffer.");
	}

	if (cluster == FREE_CLUSTER) {
		WARN(MFS_FAILURE, "Attempted read from free cluster.");
	}
	if (cluster == BAD_SECTOR) {
		WARN(MFS_FAILURE, "Attempted read from bad sector.");
	}
	if (cluster >= END_OF_FILE) {
		WARN(MFS_FAILURE, "Attempted read from EOF.");
	}

	// Calculate the Logical Block Address (LBA) position on disk
	// This converts our logical cluster number to a physical sector position
	// RESERVED_START gives us the base offset to the data area
	// uint64_t lba_pos = (uint64_t)ROOT_START(vcb) + cluster;
	uint64_t lba_pos = (uint64_t)RESERVED_START(vcb) + cluster;
	DPRINT("lba_pos: %" PRIu64, lba_pos);

	// Determine how many sectors to read based on cluster size
	// A cluster may contain multiple sectors, all of which must be read
	uint64_t lba_count = (uint64_t)vcb->sectors_per_cluster;
	DPRINT("lba_count: %" PRIu64, lba_count);

	// Perform low-level disk read operation using LBAread
	// This reads the physical sectors corresponding to our logical cluster
	if (LBAread(buf, lba_count, lba_pos) != lba_count) {
		ERR(MFS_FAILURE, "LBA read failure.");
	}

	// DDUMP(buf, CLUSTER_SIZE(vcb), "read_cluster buf");

	return MFS_SUCCESS;
}

int write_cluster(WORD cluster, void *buf) {
	if (buf == NULL) {
		INFO(MFS_FAILURE, "Attempted write from NULL buffer.");
	}

	if (cluster == BAD_SECTOR) {
		WARN(MFS_FAILURE, "Attempted write to bad sector.");
	}
	if (cluster >= END_OF_FILE) {
		WARN(MFS_FAILURE, "Attempted write to EOF.");
	}

	// Calculate the Logical Block Address (LBA) position on disk
	// This converts our logical cluster number to a physical sector position
	// uint64_t lba_pos = (uint64_t)ROOT_START(vcb) + cluster;
	uint64_t lba_pos = (uint64_t)RESERVED_START(vcb) + cluster;
	DPRINT("lba_pos: %" PRIu64, lba_pos);

	// Determine how many sectors to write based on cluster size
	// A cluster may contain multiple sectors, all of which must be written
	// atomically
	uint64_t lba_count = (uint64_t)vcb->sectors_per_cluster;
	// DPRINT("lba_count: %" PRIu64, lba_count);

	// Perform low-level disk write operation using LBAwrite
	// This writes the buffer contents to the physical sectors corresponding to
	// our logical cluster
	if (LBAwrite(buf, lba_count, lba_pos) != lba_count) {
		ERR(MFS_FAILURE, "LBA write failure.");
	}

	return MFS_SUCCESS;
}

DIRENT mkdirent(const char *name, WORD cluster, mode_t mode, uid_t uid,
				gid_t gid, BYTE attr, WORD reclen, DWORD filesize) {
	// xxx is this what we want to do in case of error? Throws the
	// responsibility further up the call stack, but should be OK ideologically
	// -- we'll just have 0'd out memory.
	DIRENT bad_dirent = {0};

	if (name == NULL || name[0] == '\0') {
		WARN(bad_dirent, "Attempted file creation with no file name.");
	}

	if ((BYTE)name[0] == DIR_TERMINATE || (BYTE)name[0] == DIR_UNUSED) {
		WARN(bad_dirent, "Attempted file creation with reserved file name.");
	}

	// Initialize a new directory entry with zeroes
	DIRENT dirent = {0};

	// Copy the filename into the directory entry, respecting the max length
	// FILENAME_SIZE includes space for the NULL terminator (-1)
	int nidx = 0;
	// xxx RECALL: FILENAME_SIZE is always -1 for NULL-terminator!
	while (name[nidx] != '\0' && nidx < FILENAME_SIZE - 1) {
		dirent.filename[nidx] = name[nidx];
		nidx++;
	}

	// Ensure the filename is properly NULL-terminated
	dirent.filename[nidx] = '\0';

	// Convert POSIX mode to our filesystem's representation (DWORD)
	// DOWNCAST checks for overflow and returns INVALID_DWORD if the value is
	// too large
	dirent.mode = DOWNCAST(mode, DWORD);
	if (dirent.mode == INVALID_DWORD) {
		ERR(bad_dirent, "DOWNCAST mode failed");
	}

	dirent.uid = DOWNCAST(uid, DWORD);
	if (dirent.uid == INVALID_DWORD) {
		ERR(bad_dirent, "DOWNCAST uid failed");
	}

	dirent.gid = DOWNCAST(gid, DWORD);
	if (dirent.gid == INVALID_WORD) {
		ERR(bad_dirent, "DOWNCAST gid failed");
	}

	// set flag and other dirent attributes
	dirent.flags = 0;
	dirent.attr = attr;
	dirent.reclen = reclen;
	dirent.filesize = filesize;

	// Set the starting cluster for this directory entry
	// This points to where the actual data begins on disk
	dirent.start_cluster = cluster;

	// Get current time for timestamps
	time_t t = time(NULL);
	struct tm *tm_time = localtime(&t);
	if (tm_time == NULL) {
		ERR(bad_dirent, "localtime failed.");
	}

	// set times and dates
	dirent.ctime = time_to_fat_time(tm_time);
	dirent.cdate = date_to_fat_date(tm_time);
	dirent.atime = time_to_fat_time(tm_time);
	dirent.adate = date_to_fat_date(tm_time);
	dirent.wtime = time_to_fat_time(tm_time);
	dirent.wdate = date_to_fat_date(tm_time);

	return dirent;
}

DIRENT *createdir(Context *ctx, DIRENT *parent, mode_t mode, uid_t uid,
				  gid_t gid, ull_t filesize) {
	if (ctx == NULL) {
		WARN(NULL, "Attempted to initialize directory with invalid context.");
	}

	// Extract key parameters from the context
	// The cluster where this directory will be stored
	WORD cluster = ctx->cluster;

	// The name of the new directory from context data field
	char *name = (char *)ctx->data;
	DPRINT("ctx->data name: %s.", name);

	// Convert filesize to our filesystem's DWORD representation
	// Check for overflow
	DWORD filesize_dword = DOWNCAST(filesize, DWORD);
	if (filesize_dword == INVALID_DWORD) {
		INFO(NULL,
			 "Attempted createdir of unsupported directory size (too large).");
	}

	// We initialize this directory's directory entry list to the size of an
	// entire cluster. If it needs to expand later, then we can handle that in
	// the mkdir routine.

	DPRINT("filesize_dword=%d", filesize_dword);
	DWORD roundup = BYTES_TO_CLUSTER_BYTES(vcb, filesize_dword);

	// Allocate memory for the directory vector (array of directory entries)
	// The size is determined by the filesize parameter
	// Using calloc ensures all bytes are initialized to zero
	DIRENT *dirvec = calloc(roundup, sizeof(DIRENT));
	if (dirvec == NULL) {
		ERR(NULL, "calloc failed.");
	}

	// Create the "." entry (self-reference)
	dirvec[DOT] = mkdirent(".", cluster, mode, uid, gid, (BYTE)DIR_ATTR,
						   (WORD)CREATEDIR_SIZE, filesize_dword);
	// Create the ".." entry (parent directory reference)
	if (parent == NULL || parent->start_cluster == cluster) {
		// root directory's parent is itself
		dirvec[DOT_DOT] =
			mkdirent("..", cluster, mode, uid, gid, (BYTE)DIR_ATTR,
					 (WORD)CREATEDIR_SIZE, filesize_dword);
	} else {
		// For all other directories, copy parent's attributes to ".." entry
		// parent->reclen + 1 because this directory is being added to parent

		// DPRINT("parent->filename: %s", parent->filename);
		// ++reclen, because we are appending it!
		dirvec[DOT_DOT] = mkdirent("..", parent->start_cluster, parent->mode,
								   parent->uid, parent->gid, parent->attr,
								   parent->reclen, parent->filesize);
	}

	// First byte is 0 to terminate this directory entry list.
	DPRINT("(WORD)CREATEDIR_SIZE: %d.", (WORD)CREATEDIR_SIZE);
	dirvec[(WORD)CREATEDIR_SIZE].filename[0] = DIR_TERMINATE;

	// Return the initialized directory vector
	// Caller is responsible for writing it to disk and managing memory
	return dirvec;
}

int destroy_dirvec(DIRENT **dirvec) {
	if (dirvec == NULL || *dirvec == NULL) {
		INFO(MFS_SUCCESS, "Directory vector already NULL, nothing to free.");
	}

	// Safety check to prevent freeing global directory structures
	if ((*dirvec)[DOT].start_cluster == rootfs[DOT].start_cluster) {
		DPRINT("FATAL: rootfs freed");
	}
	if ((*dirvec)[DOT].start_cluster == cwd[DOT].start_cluster) {
		DPRINT("FATAL: cwd freed");
	}
	// Free the memory allocated for the directory vector
	free(*dirvec);

	// Set the pointer to NULL to prevent use-after-free errors
	*dirvec = NULL;

	return MFS_SUCCESS;
}
