/**************************************************************
* GitHub-Name:: code-Wolfe, cheeto2003, agge3, kpowkitty
* Project:: Basic File System
*
* File:: b_io.c
*
* Description:: Implementation of buffered input/output operations
* for the file system. This module provides an interface similar to
* standard I/O functions (open, read, write, close)
* It handles file creation, reading, writing, and
* resource management through a file control block array
* system that coordinates with the lower-level filesystem
* components.
*
**************************************************************/

#include "api.h"
#include "freespace.h"
#include "macros.h"
#include "path.h"
#include "rootfs.h"
#include "types.h"
#include "util.h"
#include "vcb.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h> // for malloc
#include <string.h> // for memcpy
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include "b_io.h"
#include "mfs.h"

#define MAXFCBS 20 // The maximum number of files open at one time

#define CALC_EOF(fd)                                                           \
	(fcbArray[(fd)].fh.filesize -                                              \
	 (fcbArray[(fd)].loc * CLUSTER_SIZE(vcb) + fcbArray[(fd)].index))

// static array of file control blocks
b_fcb fcbArray[MAXFCBS];

// Indicates that the file control block array has not been initialized
int startup = OFF;

// Anything else that needs one time initialization can go in this routine
int b_init() {
	if (startup == ON) {
		DPRINT("b_io already initialized.");
		return MFS_SUCCESS; // already initialized
	}

	// init fcbArray to all free
	for (int i = 0; i < MAXFCBS; i++) {
		// set this fd's file handle to our sentinel uninitialized file handle
		DIRENT invalid = {0};
		fcbArray[i].fh = invalid;

		// set all this fd's members to uninitialized
		fcbArray[i].loc = INVALID_WORD;
		fcbArray[i].cluster = INVALID_WORD;
		fcbArray[i].index = INVALID_FD;
		fcbArray[i].buflen = INVALID_FD;
		fcbArray[i].flags = INVALID_FD;
		fcbArray[i].inode.start_cluster = INVALID_WORD;
		fcbArray[i].inode.index = INVALID_FD;
	}

	// turn b_io state to on
	if ((startup = ON), startup != ON) {
		ERR(MFS_FAILURE, "Startup failed.");
	}

	return MFS_SUCCESS;
}

// Method to get a free File Control Block FCB element
b_io_fd b_getFCB() {
	for (int i = 0; i < MAXFCBS; i++) {
		if (!valid_dirent(fcbArray[i].fh)) {
			DPRINT("Found valid fd: %d", i);
			// used but not assigned file handle
			fcbArray[i].fh.filename[0] = (BYTE)DIR_UNUSED;

			// set all this fd's members to used but not assigned
			fcbArray[i].loc = 0;
			fcbArray[i].cluster = INVALID_WORD;
			fcbArray[i].index = 0;
			fcbArray[i].buflen = 0;
			fcbArray[i].flags = 0;
			fcbArray[i].inode.start_cluster = INVALID_WORD;

			// will segfault if invalid index is used - we want this,
			// because that's a fatally invalid state
			fcbArray[i].inode.index = INVALID_FD;

			// get fresh buffer if it wasn't already
			if (fcbArray[i].buf != NULL) {
				free(fcbArray[i].buf);
			}
			fcbArray[i].buf = NULL;

			return i; // Not thread safe but okay for this project
		}
	}

	return MFS_FAILURE; // all in use
}

// Interface to open a buffered file
// Modification of interface for this assignment, flags match the Linux flags
// for open O_RDONLY, O_WRONLY, or O_RDWR

// b_open is called by the "user application" to open a file.  This routine is
// similar to the Linux open function.
// You will create your own file descriptor which is just an integer index into
// an array of file control blocks (fcbArray) that you maintain for each open
// file. For this assignment the flags will be read only and can be ignored.

/*
 * From `/usr/include/bits/fcntl-linux.h`:
 * 	```
 * 	#define O_RDONLY	00
 *	#define O_WRONLY	01
 *	#define O_RDWR		02
 *	```
 */
b_io_fd b_open(char *filename, int flags) {
	b_io_fd fd;

	if (startup == OFF) {
		b_init(); // Initialize our system
	}

	// Check if valid filename string.
	if (filename == NULL) {
		ERR(INVALID_FD, "Filename was NULL.");
	}

	DFLAGS(flags);

	// xxx make sure valid flags before opening

	// open(2): O_RDONLY | O_WRONLY is a logical error
	// preemptively guard against that state so we can have a simpler flag
	// comparison later in read/write (e.g., only compare O_RDONLY or O_WRONLY
	// vs. keeping track of this).
	// NOTE: Converting these to booleans, because O_RDONLY being defined as 0
	// is tricky. We first mask only the lower three bits though, so we don't
	// have confusion with other flags in the bit-field.
	int mask = flags & 0x3;
	int rdonly = (mask == 0) ? 1 : 0;
	int wronly = ((mask & O_WRONLY) != 0) ? 1 : 0;
	int rdwr = ((mask & O_RDWR) != 0) ? 1 : 0;
	if ((rdonly && wronly) || (rdonly && rdwr) || (wronly && rdwr)) {
		DPRINT("Invalid flag combination: O_RDONLY | O_WRONLY");
		INFO(INVALID_FD,
			 "Attempted b_open with invalid flag combination. See open(2)");
	}

	// xxx handle O_APPEND

	// Get fd and fileInfo from MFS.
	if ((fd = b_getFCB()), fd == MFS_FAILURE) {
		DPRINT("b_getFCB failed: fd: %d", fd);
		WARN(INVALID_FD, "Attempted b_open with full FCB");
	}

	// fh_path_info assigns flags to this file descriptor. We'll guard our
	// privileges later based on them (and the operation attempted).
	/** @note When we b_open, fh_path_info handles O_CREAT and touches the file
	 * if necessary. If O_CREAT wasn't passed, and the file doesn't exist, then
	 * we simply exit and return an INVALID_FD. If O_CREAT was passed and the
	 * file doesn't exist, then we touch in b_open and proceed as normal. */
	PathInfo *pi = fh_path_info(filename, flags);
	if (pi == NULL) { // Check if valid fileInfo.
		DPRINT("pi was NULL.");
		fcbArray[fd].fh.filename[0] = (BYTE)DIR_TERMINATE;
		fd = INVALID_FD;
		ERR(fd, "fh_path_info failed.");
	}

	// Allocate our in-memory buffer for this fd.
	assert(sizeof(BYTE) == sizeof(char));
	fcbArray[fd].buflen = CLUSTER_SIZE(vcb);
	fcbArray[fd].buf = malloc(fcbArray[fd].buflen * sizeof(BYTE));
	if (fcbArray[fd].buf == NULL) {
		destroy_path_info(&pi);
		fcbArray[fd].fh.filename[0] = (BYTE)DIR_TERMINATE;
		fd = INVALID_FD;
		ERR(fd, "malloc failed");
	}

	// debug and confirm path_info is as we expect:
	DPRINT("path_info->last_element: %s", pi->last_element);
	DPRINT("path_info->index: %d", pi->index);

	// Unroll the PathInfo and do some preprocessing so we have an easier to
	// access handle to information we need:
	// XXX we hold our own copy of the DIRENT - we should explain that more
	fcbArray[fd].fh = pi->parent_dir[pi->index];
	fcbArray[fd].fh.flags = flags;
	fcbArray[fd].flags = flags;

	// start_cluster is a static variable to the file handle, so we're safe to
	// grab a copy of it for simpler syntax
	WORD start = fcbArray[fd].fh.start_cluster;

	// Cache the first block of the file into the FCB's buffer.
	// NOTE: ONLY if the file has been created. If its only been touched, then
	// start_cluster is a sentinel value - the file currently has no filesize
	// (and allocated disk space).
	if (start == INVALID_WORD) {
		// xxx handle buffer if we don't have a filesize.
		// XXX index and filesize SHOULD account for that, and we're SAFE to
		// allocate a buffer anyway for normal operating conditions.
		DPRINT("start_cluster is INVALID_WORD. Expected state: fh_touch");
	} else {
		DPRINT("ENTER: valid start_cluster: %d", start);

		int ret = read_data(start, fcbArray[fd].buf, 1);
		if (ret != 1) { // expected read: 1 cluster
			DPRINT("read_data ret is not 1: %d", ret);

			fcbArray[fd].fh.filename[0] = (BYTE)DIR_TERMINATE;
			fd = INVALID_FD;

			free(fcbArray[fd].buf);
			fcbArray[fd].buf = NULL;
			destroy_path_info(&pi); // sets all pointers to NULL

			// WARNING: We're clobbering most of these bad returns!
			if (ret == 0) {
				ERR(fd, "read_cluster failed");
			} else if (ret > 1) {
				ERR(fd, "read_cluster failed");
			} else {
				ERR(fd, "read_cluster failed");
			}
		}

		// DDUMP(fcbArray[fd].buf, fcbArray[fd].buflen, "open buf");
	}

	// XXX HANDLE O_APPEND - IT'S A SPECIAL CIRCUMSTANCE
	if ((fcbArray[fd].fh.flags & O_APPEND) != 0) {
	}

	// set where we are in our buffer and our location on disk:
	// location is the amount of clusters before our current buffer: `loc *
	// CLUSTER_SIZE + index` is our index in our buffer in relation to our
	// location on disk
	fcbArray[fd].loc = 0;

	fcbArray[fd].cluster = start; // the current cluster we're at
	fcbArray[fd].index = 0;		  // start at index zero in the buffer

	// we write our changes to the parent directory vector to disk. We're only
	// going to carry a handle to the file (directory entry), and perform all
	// manipulations on that. At the very end, we'll look up the directory again
	// and write the changes to the file handle to that directory on disk.
	int diskres = write_data(pi->parent_dir[DOT].start_cluster, pi->parent_dir,
							 INVALID_WORD);
	if (diskres < 0) {
		// xxx more to cleanup?
		// XXX We need to double-check our cleanups all over b_io.
		// path_info cleanup:
		destroy_path_info(&pi);

		// buffer cleanup:
		free(fcbArray[fd].buf);
		fcbArray[fd].buf = NULL;

		// file handle cleanup:
		fcbArray[fd].fh.filename[0] = (BYTE)DIR_TERMINATE;
		fd = INVALID_FD;

		DPRINT("write_data failed: diskres: %d", diskres);
		ERR(fd, "write_data failed");
	}
	// xxx error check that the amount of clusters written is correct - we need
	// to round up filesize to do that, and it's not a high priority.

	// finally, setup our inode as our lookup for when we close and write to
	// disk
	fcbArray[fd].inode.start_cluster = pi->parent_dir[DOT].start_cluster;
	fcbArray[fd].inode.index = pi->index;

	destroy_path_info(&pi);

	return fd;
}

// Interface to read a buffer

// Filling the callers request is broken into three parts
// Part 1 is what can be filled from the current buffer, which may or may not be
// enough Part 2 is after using what was left in our buffer there is still 1 or
// more block
//        size chunks needed to fill the callers request.  This represents the
//        number of bytes in multiples of the blocksize.
// Part 3 is a value less than blocksize which is what remains to copy to the
// callers buffer
//        after fulfilling part 1 and part 2.  This would always be filled from
//        a refill of our buffer.
//  +-------------+------------------------------------------------+--------+
//  |             |                                                |        |
//  | filled from |  filled direct in multiples of the block size  | filled |
//  | existing    |                                                | from   |
//  | buffer      |                                                |refilled|
//  |             |                                                | buffer |
//  |             |                                                |        |
//  | Part1       |  Part 2                                        | Part3  |
//  +-------------+------------------------------------------------+--------+

// b_read functions just like its Linux counterpart read.  The user passes in
// the file descriptor (index into fcbArray), a buffer where thay want you to
// place the data, and a count of how many bytes they want from the file.
// The return value is the number of bytes you have copied into their buffer.
// The return value can never be greater then the requested count, but it can
// be less only when you have run out of bytes to read.  i.e. End of File
int b_read(b_io_fd fd, char *buffer, int count) {
	// BEGIN: Guard and setup correct state
	DPRINT("BEGIN: Precondition check");

	if (startup == OFF) {
		b_init(); // Initialize our system
	}

	// check that fd is between 0 and (MAXFCBS-1)
	if ((fd < 0) || (fd >= MAXFCBS)) {
		return MFS_FAILURE; // invalid file descriptor
	}

	// and check that the specified FCB is actually in use
	// if (fcbArray[fd].pi == NULL) // File not open for this descriptor
	//{
	//	return MFS_FAILURE;
	//}
	if (!valid_dirent(fcbArray[fd].fh)) {
		return MFS_FAILURE;
	}

	if (count < 0) {
		// invalid count
		return MFS_FAILURE;
	}

	if (buffer == NULL) {
		// invalid buffer
		return MFS_FAILURE;
	}

	DPRINT("END: Precondition check");

	// DDUMP(buffer, count, "Caller's buffer (BEFORE)");
	// DDUMP(fcbArray[fd].buf, fcbArray[fd].buflen, "b_io buffer (BEFORE)");

	if (fcbArray[fd].fh.flags & O_WRONLY) { // if true
		DPRINT("Attempted b_read with O_WRONLY flag");
		return MFS_FAILURE;
	}

	DFLAGS(fcbArray[fd].fh.flags);
	// END: Guard and setup correct state

	// BEGIN: Extract static variables onto the stack that will not change
	// (changes are to be applied directly to the file handle in the FCB).
	const char *filename = (const char *)fcbArray[fd].fh.filename;
	DWORD filesize = fcbArray[fd].fh.filesize;
	int buflen = fcbArray[fd].buflen;

	DPRINT("b_read (ENTER): "
		   "fd=%d, filename=%s, filesize=%d, count=%d, cluster=%d, loc=%d, "
		   "index=%d",
		   fd, filename, filesize, count, fcbArray[fd].cluster,
		   fcbArray[fd].loc, fcbArray[fd].index);
	// END: Extract static variables onto the stack that will not change.

	// BEGIN: Adjust caller's count for EOF.
	DWORD currloc = fcbArray[fd].loc * CLUSTER_SIZE(vcb) + fcbArray[fd].index;
	DPRINT("currloc: %d", currloc);
	if (currloc >= filesize) { // at EOF
		DPRINT("currloc exceeds END_OF_FILE - returning zero bytes read");
		return 0;
	}

	if (currloc + count > filesize) { // count exceeds EOF
		DPRINT(
			"Caller's requested count exceeds EOF - adjusting caller's count");
		count = filesize - currloc;
		DPRINT("count (AFTER): %d", count);
	}
	// END: Adjust caller's count for EOF.

	// BEGIN: Calculate the three parts of our read request.
	DPRINT("count (FINAL): %d", count);

	// Bytes remaining in our current buffer.
	int bufrem = buflen - fcbArray[fd].index;
	DPRINT("bufrem: %d", bufrem);

	// We have three parts to our read request:
	// 	part1: We can satisfy the request in our current buffer.
	// 	part2: We must read bytes from disk.
	// 	part3: Refilling our buffer.
	int part1 = 0;
	int part2 = 0;
	int part3 = 0;
	WORD clusters = 0;
	if (bufrem >= count) {
		DPRINT("read request fulfilled in b_io buffer (setup)");
		part1 = count;
		// part2 = 0;
		// part3 = 0;
	} else {
		DPRINT("read request needs to be read from disk");
		part1 = bufrem;

		clusters = BYTES_TO_CLUSTERS(vcb, count - bufrem);
		DPRINT("clusters: %d", clusters);

		// we want one less cluster than the overflow, because we'll read the
		// overflow cluster into our buffer and satisfy the request there (and
		// keep the rest of our buffer for the next request).
		assert(clusters > 0);
		clusters--;

		part2 = clusters * CLUSTER_SIZE(vcb);
		part3 = count - bufrem - part2;

		DPRINT("clusters: %d", clusters);
		DPRINT("read-ahead bytes: %d", part3);
	}

	// assert our state is correct:
	assert(part1 >= 0 && part2 >= 0 && part3 >= 0);
	assert(part1 + part2 + part3 == count);
	assert(part1 <= buflen && part3 <= buflen);
	// END: Calculate the three parts of our read request.

	// EDGE-CASE: we can stumble into a state where 0 is the offset we have left
	// in our buffer. In that case, we DO NOT return 0 bytes read - we proceed
	// anyway and look at our other parts (the request may have bytes to read in
	// the other parts and we just had 0 bytes left in our buffer).
	// if (part1 < 1) {
	//	DPRINT("Caller requested zero bytes read - returning zero bytes read");
	//	return 0; // 0 bytes read from buffer
	//}

	// BEGIN: We can satisify the request in our current buffer.
	if (part1 == count) {
		DPRINT("fd: %d: read request fulfilled in b_io buffer (execution)", fd);
		// DDUMP(fcbArray[fd].buf + fcbArray[fd].index, part1, "b_io buf");

		memcpy(buffer, fcbArray[fd].buf + fcbArray[fd].index, part1);
		fcbArray[fd].index += part1;

		DDUMP(buffer, part1, "Caller's buf");

		DPRINT("b_read (EXIT): "
			   "fd=%d, filename=%s, filesize=%d, count=%d, cluster=%d, loc=%d, "
			   "index=%d",
			   fd, filename, filesize, count, fcbArray[fd].cluster,
			   fcbArray[fd].loc, fcbArray[fd].index);

		return part1;
	}
	// END: We can satisify the request in our current buffer.

	// BEGIN: Part 2
	// First, copy what we have remaining in our buffer into the caller's
	// buffer.
	memcpy(buffer, fcbArray[fd].buf + fcbArray[fd].index, part1);

	// Set cluster to next cluster, since we've advanced past our buffer
	DPRINT("current cluster: %d", fcbArray[fd].cluster);
	fcbArray[fd].cluster = next_cluster(fcbArray[fd].cluster);
	DPRINT("next cluster (now current): %d", fcbArray[fd].cluster);

	// advance loc by one (we were at the cluster EXACTLY AT the start of our
	// buffer before).
	fcbArray[fd].loc++;

	// Next, call MFS read API.
	int ret;
	DPRINT("read_data: non-overflow clusters start: %d", fcbArray[fd].cluster);
	DPRINT("read_data: non-overflow clusters amount: %d", clusters);
	if ((ret = read_data(fcbArray[fd].cluster, buffer + part1, clusters)) ==
		MFS_FAILURE) {
		// read error
		ERR(MFS_FAILURE, "read_data failed");
	}

	// traverse the FAT from our starting cluster to find the correct new
	// cluster we're at.
	Context ctx;
	ctx.cluster = fcbArray[fd].cluster;
	ctx.data = NULL;
	ctx.clusters = clusters;
	DPRINT("part2 cluster (BEFORE): %d", ctx.cluster);
	DPRINT("clusters to traverse: %d", ctx.clusters);

	if ((ret = traverse_fat(NULL, &ctx)), ret < 0) {
		// XXX HANDLE ERROR STATE
		ERR(MFS_FAILURE, "traverse_fat failed");
	}

	if (ret < 1) {
		// if we traversed 0 clusters, then we DO NOT advance our cluster - our
		// cluster points at the correct next read. Our only expected state here
		// is that part2 is 0 (and our previous read_data was a no-op disk
		// read).
		assert(part2 == 0);
		fcbArray[fd].cluster = ctx.cluster;
	} else {
		// if we traversed >0 clusters, then our cluster points at previous and
		// we need to iterate to next
		fcbArray[fd].cluster = next_cluster(ctx.cluster);
	}
	DPRINT("part2 cluster (AFTER): %d", ctx.cluster);
	DPRINT("fcbArray[%d].cluster: %d", fd, fcbArray[fd].cluster);
	// END: Part 2

	// BEGIN: Part 3
	// read the overflow cluster into our buffer
	DPRINT("read_data: overflow cluster start: %d", fcbArray[fd].cluster);
	if ((ret = read_data(fcbArray[fd].cluster, fcbArray[fd].buf, 1)), ret < 0) {
		// read error
		ERR(ret, "read_data failed");
	}
	DPRINT("read_data ret (AFTER): %d", ret);

	// Copy the rest of the bytes the caller requested.
	if (part3 > 0) {
		memcpy(buffer + part1 + part2, fcbArray[fd].buf, part3);
	}
	fcbArray[fd].buflen = CLUSTER_SIZE(vcb);

	// Advance location by the amount of clusters we read. This will make us
	// point at the cluster before our buffer, so we can `loc *
	// CLUSTER_SIZE(vcb) + index` to know our current location.
	fcbArray[fd].loc += clusters;
	DPRINT("loc (AFTER): %d", fcbArray[fd].loc);

	// Update the FCB with our buffer information.
	fcbArray[fd].index = part3;
	// END: Part 3

	DPRINT("b_read (EXIT): "
		   "fd=%d, filename=%s, filesize=%d, count=%d, cluster=%d, loc=%d, "
		   "index=%d",
		   fd, filename, filesize, part1 + part2 + part3, fcbArray[fd].cluster,
		   fcbArray[fd].loc, fcbArray[fd].index);

	// DDUMP(buffer, count, "Caller's buffer (AFTER)");

	// Total bytes we read.
	return (part1 + part2 + part3);
}

// Interface to Close the file
// b_close frees and allocated memory and places the file control block back
// into the unused pool of file control blocks.
int b_close(b_io_fd fd) {
	// BEGIN: Guard and setup correct state
	DPRINT("BEGIN: Precondition check");
	DPRINT("fd: %d", fd);
	// DDUMP((BYTE*)&fcbArray[fd].fh, sizeof(DIRENT), "file handle");

	if (startup == OFF) {
		// if b_io is not initialized then the caller has tried to create an
		// invalid state (b_io should always be initialized at the point b_close
		// is called) - we simply return failure and don't do anything further.
		// The client is responsible for using our API in the correct startup
		// sequence (we also wouldn't have much to do even if we did b_init
		// here, because we have to assume all file descriptors provided to us
		// are bad if we're not initialized.
		return MFS_FAILURE;
	}

	// check that fd is between 0 and (MAXFCBS-1)
	if ((fd < 0) || (fd >= MAXFCBS)) {
		return MFS_FAILURE; // invalid file descriptor
	}

	// Guard: is this a valid fd?
	if (!valid_dirent(fcbArray[fd].fh)) {
		return MFS_SUCCESS;
	}

	DPRINT("fcbArray[%d].fi was valid.", fd);

	DPRINT("END: Precondition check");
	// END: Guard and setup correct state

	/** @note Two procedures we need to do here:
	 * (1) Set the fd to unitialized in the fcbArray
	 * (2) Free allocated resources
	 */

	// BEGIN: Commit file handle to disk.
	// Clear the file handle of any b_open flags (we
	// should not persist those past this file descriptor's b_io instance).
	fcbArray[fd].fh.flags = 0;

	// rootfs and cwd own their write procedure; they're also in memory always.
	// If our inode's parent is rootfs or cwd, then assign our file handle
	// directly to memory, skip the normal disk sync procedure, and just perform
	// cleanup. Else, we do our normal disk sync procedure.
	// XXX do we need to sync start_cluster with cwd AND rootfs here? or is this
	// fine? either rootfs will equal cwd (and set both), or they'll be
	// different and we'll handle them differently, so this SHOULD be fine.
	if (fcbArray[fd].inode.start_cluster == rootfs[DOT].start_cluster) {
		rootfs[fcbArray[fd].inode.index] = fcbArray[fd].fh;
		DPRINT("b_close on rootfs");
	} else if (fcbArray[fd].inode.start_cluster == cwd[DOT].start_cluster) {
		cwd[fcbArray[fd].inode.index] = fcbArray[fd].fh;
		DPRINT("b_close on cwd");
	} else {
		DPRINT("b_close on disk DE");
		// sync to disk - we may have made changes to the file handle, thus also
		// making changes to the directory we no longer have loaded. Recall: We
		// only write if not rootfs or cwd, because those are the owners of
		// their write procedure.
		DIRENT preparent[CLUSTER_SIZE(vcb)];
		// partial load of first cluster, to find filesize for full load.
		int read_res =
			read_data(fcbArray[fd].inode.start_cluster, preparent, 1);
		if (read_res < 0) {
			DPRINT("read_data failed: read_res: %d", read_res);
			// xxx more error checking?
			ERR(read_res, "read_data failed");
		}

		DIRENT parent[BYTES_TO_CLUSTER_BYTES(vcb, preparent[DOT].filesize)];
		read_res =
			read_data(fcbArray[fd].inode.start_cluster, parent, INVALID_WORD);
		if (read_res < 0) {
			DPRINT("read_data failed: read_res: %d", read_res);
			// xxx more error checking?
			ERR(read_res, "read_data failed");
		}

		parent[fcbArray[fd].inode.index] = fcbArray[fd].fh;
		int write_res =
			write_data(parent[DOT].start_cluster, parent, INVALID_WORD);
		if (write_res < 0) {
			DPRINT("write_data failed: write_res: %d", write_res);
			ERR(write_res, "write_data failed");
		}
	}
	// END: Commit file handle to disk.

	// BEGIN: Commit buffer to disk (if valid), and cleanup buffer.
	if (fcbArray[fd].buf != NULL) {
#ifdef DEBUG
		DPRINT("fcbArray[%d].buf was valid.", fd);

		// peek ahead to see the state of the FAT, to make sure cluster indexes
		// are where they should be
		WORD curr_cluster = fcbArray[fd].cluster;
		DPRINT("fd %d: current cluster: %d", fd, curr_cluster);
		DPRINT("END_OF_FILE: %d", END_OF_FILE);

		if (curr_cluster < FREE_CLUSTER) {
			DPRINT("fd %d: next cluster: %d", fd, fat[curr_cluster]);

			if (fat[curr_cluster] < FREE_CLUSTER) {
				WORD next_cluster = fat[curr_cluster];
				DPRINT("fd: %d: next next cluster: %d", fd, fat[next_cluster]);
			}
		}
#endif
		// make sure that we actually created the file somewhere in b_io, and
		// that it's not still in a touched state.
		if (fcbArray[fd].fh.start_cluster == INVALID_WORD) {
			// if we touched a file, these conditions should ALWAYS be true. If
			// they're not, we've arrived at a fatally bad state somewhere.
			assert(fcbArray[fd].fh.filesize == 0);
			assert(fcbArray[fd].index == 0);
			assert(fcbArray[fd].loc == 0);
			assert(fcbArray[fd].cluster == INVALID_WORD);

			// our file was created, and we write our buffer to the cluster
			// we're at in the file.
			// NOTE: We do this even if we've only read. If we've read and
			// there's no write changes, then it SHOULD do nothing. However, we
			// can have mixed read/write in the same buffer and we should commit
			// that state. Our state on disk is a mirror of what's in our buffer
			// - we simply have the buffer to cache disk in memory for faster
			// access time.
		} else {
			int ret;
			if ((ret = write_data(fcbArray[fd].cluster, fcbArray[fd].buf, 1)),
				ret < 0) {
				DPRINT("write_data fail: start_cluster: %d",
					   fcbArray[fd].cluster);
				// write error
				ERR(ret, "write_data failed.");
			}

			DPRINT("Successful write_data on fd %d.", fd);

			DPRINT("ret: %d", ret);
			if (ret != 1) {
				// we've already grown so this is a pretty FATAL error.
				DPRINT("grew filesystem but write_data still failed");
				// ERR(ret, "grew filesystem but write_data still failed");
			}
		}

		free(fcbArray[fd].buf);
		fcbArray[fd].buf = NULL;
	}
	// BEGIN: Commit buffer to disk (if valid), and cleanup buffer.

	// now, set our file handle to invalid, since that's our sentinel value
	// we no longer have an open file handle.
	DIRENT invalid = {0};
	fcbArray[fd].fh = invalid;

	// set all b_io's members to uninitialized (same as b_init default
	// initializes them to).
	fcbArray[fd].loc = INVALID_WORD;
	fcbArray[fd].cluster = INVALID_WORD;
	fcbArray[fd].index = INVALID_FD;
	fcbArray[fd].buflen = INVALID_FD;
	fcbArray[fd].flags = INVALID_FD;
	fcbArray[fd].inode.start_cluster = INVALID_WORD;
	fcbArray[fd].inode.index = INVALID_FD;
	// END: Cleanup

	DPRINT("Successful b_close on fd %d.", fd);
	return MFS_SUCCESS;
}

//  +-------------+------------------------------------------------+-----------+
//  |             |                                                |           |
//  | write to    |  write directly to disk (in multiples of       | write     |
//  | in-memory   |  cluster size)                                 | remainder |
//  | buffer      |                                                | to buffer |
//  | (written if |                                                |           |
//  | filled)        |                                                | | | | |
//  | |   Part 1    |                   Part 2                       | Part 3 |
//  +-------------+------------------------------------------------+-----------+
//
int b_write(b_io_fd fd, char *buffer, int count) {
	// BEGIN: Guard and setup correct state.
	DPRINT("BEGIN: Precondition check");

	if (startup == OFF) {
		b_init(); // Initialize our system
	}

	// check that fd is between 0 and (MAXFCBS-1)
	if ((fd < 0) || (fd >= MAXFCBS)) {
		return MFS_FAILURE; // invalid file descriptor
	}

	// and check that the specified FCB is actually in use
	// if (fcbArray[fd].pi == NULL) { // File not open for this descriptor
	//	return MFS_FAILURE;
	//}
	if (!valid_dirent(fcbArray[fd].fh)) {
		return MFS_FAILURE;
	}

	if (count < 0) {
		// zero bytes written
		// xxx should we have a better error?
		INFO(count, "Attempted b_write of negative byte count");
	}

	if (buffer == NULL) {
		// invalid buffer
		return MFS_FAILURE;
	}

	DPRINT("END: Precondition check");

	// DDUMP(buffer, count, "Caller's buffer");

	if (fcbArray[fd].fh.flags & O_RDONLY) { // if true
		DPRINT("Attempted b_write with O_RDONLY flag");
		return MFS_FAILURE;
	}
	// END: Guard and setup correct state.

	// BEGIN: Handle O_TRUNC flag.
	// If we've reached this point then we have the conditions that might allow
	// an O_TRUNC flag. Handle that BEFORE anything else further, because it
	// will reset the file to an unitialized state. We should have that state
	// FIRST, before we perform our write logic. Our write logic will then
	// handle an uninitialized file from O_TRUNC as any other uninitialized
	// file.
	if ((fcbArray[fd].fh.flags & O_TRUNC) != 0) {
		int trunc_res;
		if ((trunc_res = fh_trunc(&fcbArray[fd].fh)),
			trunc_res != MFS_SUCCESS) {
			if (trunc_res < 0) {
				ERR(trunc_res, "fh_trunc failed");
			}
			ERR(trunc_res, "Partial failure of fh_trunc\n"
						   "Filesystem may be corrupted");
		}

		// unset O_TRUNC after we've truncated once - we don't keep
		// re-truncating
		fcbArray[fd].fh.flags &= ~O_TRUNC;
	}

	DFLAGS(fcbArray[fd].fh.flags);
	// END: Guard and setup correct state

	// BEGIN: Extract static variables onto the stack that will not change

	// BEGIN: Extract static variables onto the stack that will not change
	// (changes are to be applied directly to the file handle in the FCB).
	const char *filename = (const char *)fcbArray[fd].fh.filename;
	WORD start = fcbArray[fd].fh.start_cluster;
	int buflen = fcbArray[fd].buflen;

	DPRINT("b_write (ENTER): "
		   "fd=%d, filename=%s, filesize=%d, count=%d, cluster=%d, loc=%d, "
		   "index=%d",
		   fd, filename, fcbArray[fd].fh.filesize, count, fcbArray[fd].cluster,
		   fcbArray[fd].loc, fcbArray[fd].index);
	// END: Extract static variables onto the stack that will not change.

	// BEGIN: Adjust caller's count for EOF (e.g., see if we can grow filesize
	// or guard against a bad state if we can't).
	// Bytes remaining in our current buffer.
	int bufrem = buflen - fcbArray[fd].index;

	DWORD currloc = fcbArray[fd].loc * CLUSTER_SIZE(vcb) + fcbArray[fd].index;
	DPRINT("currloc: %d", currloc);
	if (currloc > fcbArray[fd].fh.filesize) { // past EOF
		// We can write PAST END_OF_FILE if we're AT END_OF_FILE (i.e., 0 past).
		// However, if we're in a bad state where we're past END_OF_FILE
		// (i.e., >0 past) we can't write - we have a detached write head. This
		// error addresses that state.
		// XXX There may need to be more graceful handling and error correcting
		// here or elsewhere, because we should never have a detached write
		// head!
		DPRINT("Attempted b_write past END_OF_FILE");
		WARN(MFS_FAILURE, "Attempted b_write past END_OF_FILE");
	}

	// first, grow file if we need to grow. (we don't want a bad state in close
	// where we haven't grown our file either - close should only have to commit
	// to disk and shouldn't worry about growing.)
	if (currloc + count > fcbArray[fd].fh.filesize) { // count exceeds EOF
		DPRINT("BEGIN: Request exceeds filesize check");
		DPRINT("Request: %d", currloc + count);
		DPRINT("filesize: %d", fcbArray[fd].fh.filesize);

		// Two conditions:
		// 	(1) We only have a "touched" file with filesize 0 - we need to fully
		// 	create it in that case.
		// 	(2) We have an already created file and we need to extend it.

		// Case 1: touched file that hasn't been created.
		// we'll only be in this state if we touched with O_CREAT, so it's safe
		// to proceed to actual disk creation.
		// XXX Make sure this is ALWAYS the case.
		if (start == INVALID_WORD) {
			DPRINT("ENTER: File needs to be created (was only touched)");
			ull_t count_ull = (ull_t)count;
			int ret;
			if ((ret = fh_create(&fcbArray[fd].fh, count_ull)), ret < 0) {
				ERR(ret, "fh_create failed");
			}

			// We know that after we fh_create we previously had a touched file
			// with INVALID_WORD as it's start_cluster. We need to assign the
			// cluster we're at in b_io as that new start_cluster.
			fcbArray[fd].cluster = fcbArray[fd].fh.start_cluster;
			DPRINT("start_cluster (AFTER): %d", fcbArray[fd].fh.start_cluster);

			// We're setting these too, because they should be consistent with
			// that assumption, and our expected state should align.
			// XXX However, if there's unexpected state at a different point,
			// then these might be the problem!
			fcbArray[fd].index = 0;
			fcbArray[fd].loc = 0;

			// fh_create sets filesize, so we keep what it set and do nothing
			// else.

			DPRINT("EXIT: File needs to be created (was only touched)");

			// Case 2: need to extend an existing file
		} else {
			DPRINT("ENTER: File size needs to be grown on disk");
			// safe unsigned subtraction because of strict less than equality
			DWORD diff = currloc + count - fcbArray[fd].fh.filesize;

			// xxx refactor this so that we can safely call from our current
			// cluster and skip iterations. It might do that safely right now,
			// but we should confirm before trying!
			Chunk *chunk = free_grow(start, fcbArray[fd].fh.filesize + diff);
			if (chunk != NULL) {
				DWORD chunk_size = chunk->size;

				// we just commit here even though we don't have data, to mark
				// our sectors in the FAT as used.
				// XXX There's probably a more elegant way to do this to avoid
				// this redudant operation.
				int ret;
				if ((ret = free_commit(&chunk)), ret < 0) {
					// XXX cleanup bad state - could be caught in invalid
					// state on this exit
					ERR(ret, "free_commit failed");
				}

				// if we didn't get as much size as we asked then we need to
				// adjust count
				if (chunk_size < diff) {
					DPRINT("Not enough size on disk for size of grow");
					DPRINT("chunk_size: %d", chunk_size);
					DPRINT("diff: %d", diff);
					// we asked for diff from free_grow, so we subtract the
					// difference between what we asked and what we got from
					// count.
					count -= (diff - chunk_size);
					DPRINT("count (AFTER): %d", count);
				}

				/** @note We discard an error if Chunk is NULL, since free_grow
				 * is the handler of logging its errors. We round up from our
				 * current difference to the next cluster and adjust count
				 * accordingly. */
				// case: we didn't grow on disk, we had more room in our
				// cluster. calculate accordingly
			} else {
				DWORD filesize_rem =
					BYTES_TO_CLUSTERS(vcb, fcbArray[fd].fh.filesize) *
					CLUSTER_SIZE(vcb);
				DWORD diff_rem = diff;

				if (filesize_rem < fcbArray[fd].fh.filesize + diff) {
					// in this case, filesize remaining should always be equal
					// to or greater than `filesize + diff`. If it's NOT, then
					// we couldn't allocate more disk space - we're at a full
					// disk state. We adjust to max we can write, and write what
					// we can in the current clusters we already have allocated.
					DPRINT("filesize_rem=%d, filesize=%d, diff=%d",
						   filesize_rem, fcbArray[fd].fh.filesize, diff);

					// we never expect an underflow here, but we assert that's
					// the case before proceeding to an uncaught underflow
					assert(filesize_rem >= fcbArray[fd].fh.filesize);
					diff_rem = filesize_rem - fcbArray[fd].fh.filesize;
				}

				if (diff_rem < diff) {
					count -= diff - diff_rem;
					DPRINT("count (AFTER): %d", count);
				}
			}

			DPRINT("count (AFTER): %d", count);

			DPRINT("filesize (BEFORE): %d", fcbArray[fd].fh.filesize);
			fcbArray[fd].fh.filesize += count;
			DPRINT("filesize (AFTER): %d", fcbArray[fd].fh.filesize);

			DPRINT("EXIT: File size needs to be grown on disk");
		}
	}
	DPRINT("END: Request exceeds filesize check");
	// END: Adjust caller's count for EOF.

	// BEGIN: Calculate the three parts of our read request.
	// We have three parts to our write request:
	// 	part1: We have space left in our buffer, so we'll cache in memory.
	// 	part2: We write directly to disk in clusters.
	// 	part3: We write the overflow into our buffer.
	int part1 = 0;
	int part2 = 0;
	int part3 = 0;
	WORD clusters = 0;
	if (bufrem >= count) {
		DPRINT("Request filled in b_io buffer");
		DPRINT("bufrem: %d", bufrem);
		DPRINT("count: %d", count);
		part1 = count;
		// part2 = 0;
		// part3 = 0;
	} else {
		DPRINT("Request needs to be written to disk");
		part1 = bufrem;

		clusters = BYTES_TO_CLUSTERS(vcb, count - bufrem);
		DPRINT("clusters (BEFORE BUF): %d", clusters);

		// if we've passed part1, then our expected state is that we need to
		// write AT LEAST one cluster to disk. If we're not at that state, then
		// we should have remained in part1. We're also going to decrement
		// clusters by one, so that we write the last cluster in our write-ahead
		// buffer. This confirms that we're in a correct state at this point.
		assert(clusters > 0);

		// we want one less cluster than the overflow, because we'll read the
		// overflow cluster into our buffer and satisfy the request there (and
		// keep the rest of our buffer for the next request).
		clusters--;

		part2 = clusters * CLUSTER_SIZE(vcb);
		part3 = count - bufrem - part2;

		DPRINT("clusters: (AFTER BUF): %d", clusters);
		DPRINT("bytes: %d", part2);
	}

	// assert our state is correct:
	assert(part1 >= 0 && part2 >= 0 && part3 >= 0);
	assert(part1 + part2 + part3 == count);
	assert(part1 <= buflen && part3 <= buflen);
	// END: Calculate the three parts of our read request.

	// EDGE-CASE: same as b_read: we can stumble into a state where we have 0
	// bytes left in our buffer, BUT we have parts after that. We SHOULD
	// continue regardless.
	/* DEBUG:
	 * 	[DEBUG] test.c:2439: TEST_B_cp: readcnt2: 200
	 * 	[DEBUG] test.c:2440: TEST_B_cp: writecnt2: 200
	 * 	[DEBUG] test.c:2441: TEST_B_cp: totalcnt2: 12800
	 * 	...
	 * 	[DEBUG] b_io.c:892: b_write: bytes: 0
	 * 	[DEBUG] b_io.c:896: b_write: Caller wrote zero bytes
	 * 	[DEBUG] test.c:2439: TEST_B_cp: readcnt2: 200
	 * 	[DEBUG] test.c:2440: TEST_B_cp: writecnt2: 0
	 * 	[DEBUG] test.c:2441: TEST_B_cp: totalcnt2: 13000
	 * EXPLANATION:
	 * 	12800 is evenly divisible by 512, which results
	 * 	in this condition being met (INVALIDLY).
	 */
	//
	// if (part1 < 1) {
	//	DPRINT("Caller wrote zero bytes");
	//	return 0; // 0 bytes written to buffer
	//}

	// BEGIN: We can satisify the request in our current buffer.
	if (part1 == count) {
		memcpy(fcbArray[fd].buf + fcbArray[fd].index, buffer, part1);
		fcbArray[fd].index += part1;

		DPRINT("b_write (EXIT): "
			   "fd=%d, filename=%s, filesize=%d, count=%d, cluster=%d, loc=%d, "
			   "index=%d",
			   fd, filename, fcbArray[fd].fh.filesize, count,
			   fcbArray[fd].cluster, fcbArray[fd].loc, fcbArray[fd].index);

		return part1;
	}
	// END: We can satisify the request in our current buffer.

	// BEGIN: Part 2
	// First, we fill the rest of our in-memory buffer and then immediately
	// commit it to disk:
	memcpy(fcbArray[fd].buf + fcbArray[fd].index, buffer, part1);
	int ret;
	if ((ret = write_data(fcbArray[fd].cluster, fcbArray[fd].buf, 1)),
		ret < 0) {
		ERR(ret, "write_data failed");
	}

	// BEGIN: Advance to next cluster.
	// Set cluster to next cluster, since we've advanced past our buffer
	DPRINT("current cluster: %d", fcbArray[fd].cluster);
	fcbArray[fd].cluster = next_cluster(fcbArray[fd].cluster);
	assert(fcbArray[fd].cluster < FREE_CLUSTER);
	DPRINT("next cluster (now current): %d", fcbArray[fd].cluster);

	/* The alternative, better-fitting our API way of doing this:
	 *	// traverse the FAT to find the next cluster after the cluster we just
	 *	// wrote.
	 *	Context ctx;
	 *	ctx.cluster = fcbArray[fd].cluster;
	 *	ctx.data = NULL;
	 *	ctx.clusters = 1;
	 *	int res;
	 *	if ((res = traverse_fat(NULL, &ctx)), res < 0) {
	 *		// XXX HANDLE ERROR STATE
	 *		ERR(MFS_FAILURE, "traverse_fat failed");
	 *	}

	 *	if (res != 1) {
	 *		// XXX We did not get next cluster. With how we've laid out our FAT,
	 *		// there should always be a next cluster in this situation. We need
	 to *		// adjust our logic here if that's not the case. *
	 DPRINT("Did not find next cluster!"); *	}

	 *	// set our current cluster to the next cluster - for the larger write of
	 *	// this procedure.
	 *	// XXX We should have guarded to where this is always correct (i.e.,
	 cluster *	// is NOT END_OF_FILE!). *	fcbArray[fd].cluster = ctx.cluster;
	 */

	// advance loc by one (we were at the cluster EXACTLY AT the start of our
	// buffer before).
	fcbArray[fd].loc++;

	// NOTE: When we advance to the next cluster, hypothetically the next
	// cluster could be
	// END_OF_FILE. Our previous file grow operations should have guarded
	// against that, or adjusted count to where we don't reach this point with
	// that case. We assert this is not the case, because our previous
	// assumptions have failed us and we should not proceed if it is (we CAN NOT
	// write to fat[END_OF_FILE].
	assert(fcbArray[fd].cluster < FREE_CLUSTER);
	// END: Advance to next cluster.

	// Call MFS write API for large read.
	DPRINT("fcbArray[%d].cluster (CURRENT): %d", fd, fcbArray[fd].cluster);
	if ((ret = write_data(fcbArray[fd].cluster, buffer + part1, clusters)),
		ret < 0) {
		// write error
		ERR(ret, "write_data failed");
	}

	if (ret < clusters) {
		// we've already grown so this is a pretty FATAL error.
		DPRINT("grew filesystem but write_data still failed");
		ERR(ret, "grew filesystem but write_data still failed");
	}

	// traverse the FAT from our starting cluster to find the correct new
	// cluster we're at.
	Context ctx;
	ctx.cluster = fcbArray[fd].cluster;
	ctx.data = NULL;
	ctx.clusters = clusters;
	DPRINT("part2 cluster (BEFORE): %d", ctx.cluster);
	DPRINT("clusters to traverse: %d", ctx.clusters);

	if ((ret = traverse_fat(NULL, &ctx)), ret < 0) {
		// XXX HANDLE ERROR STATE
		ERR(MFS_FAILURE, "traverse_fat failed");
	}

	DPRINT("cluster end: %d", ctx.cluster);
	DPRINT("cluster next: %d", fat[ctx.cluster]);

	if (ret < 1) {
		fcbArray[fd].cluster = ctx.cluster;
	} else {
		fcbArray[fd].cluster = next_cluster(ctx.cluster);
		assert(fcbArray[fd].cluster < FREE_CLUSTER);
	}
	DPRINT("part2 cluster (AFTER): %d", ctx.cluster);
	DPRINT("fcbArray[%d].cluster: %d", fd, fcbArray[fd].cluster);
	// END: Part 2

	// BEGIN: Part 3
	// First, we need to re-read off disk into our buffer, so our write/read
	// cache has the same state as disk. NOTE: We do this because even though
	// we're writing, we reuse our buffer for reads and writes. At this point we
	// only the know the state up to part3 from our write, but after part3 we
	// may immediately read and that should be what's on disk.
	if ((ret = read_data(fcbArray[fd].cluster, fcbArray[fd].buf, 1)), ret < 0) {
		ERR(ret, "read_data failed");
	}

	// "write" the overflow cluster to our memory buffer
	memcpy(fcbArray[fd].buf, buffer + part1 + part2, part3);
	fcbArray[fd].buflen = CLUSTER_SIZE(vcb);

	// Advance location by the amount of clusters we wrote. This will make us
	// point at the cluster before our buffer, so we can `loc *
	// CLUSTER_SIZE(vcb) + index` to know our current location.
	fcbArray[fd].loc += clusters;

	// Update the FCB with our buffer information.
	fcbArray[fd].index = part3;
	// END: Part 3

	DPRINT("b_write (EXIT): "
		   "fd=%d, filename=%s, filesize=%d, count=%d, cluster=%d, loc=%d, "
		   "index=%d",
		   fd, filename, fcbArray[fd].fh.filesize, part1 + part2 + part3,
		   fcbArray[fd].cluster, fcbArray[fd].loc, fcbArray[fd].index);

	// Total bytes we wrote
	return (part1 + part2 + part3);
}

// Interface to seek function
int b_seek(b_io_fd fd, off_t offset, int whence) {
	/*
	 * lseek(2):
	 * 	whence:
	 * 		SEEK_SET
	 * 		SEEK_CUR
	 * 		SEEK_END
	 *
	 * 		SEEK_DATA
	 * 		SEEK_HOLE
	 */

	// check that fd is between 0 and (MAXFCBS-1)
	if ((fd < 0) || (fd >= MAXFCBS)) {
		return MFS_FAILURE; // invalid file descriptor
	}

	// and check that the specified FCB is actually in use
	// if (fcbArray[fd].pi == NULL) // File not open for this descriptor
	//{
	//	return MFS_FAILURE;
	//}
	if (!valid_dirent(fcbArray[fd].fh)) {
		return MFS_FAILURE;
	}

	// xxx handle flags
	// xxx upon initial implementation it doesn't seem like there's much
	// handling to do

	const char *filename = (const char *)fcbArray[fd].fh.filename;
	int filesize = fcbArray[fd].fh.filesize;
	int index = fcbArray[fd].index;
	int buflen = fcbArray[fd].buflen;
	DPRINT("b_seek [branch]: fd=%d, filename=\"%s\", filesize=%d, buflen=%d, "
		   "offset=%ld, whence=%d",
		   fd, filename, filesize, buflen, (long)offset, whence);
	WORD cluster = DOWNCAST(fcbArray[fd].loc, WORD);
	if (cluster == INVALID_WORD) {
		WARN(MFS_FAILURE,
			 "Attempted b_read of unsupported file size (too large)");
	}

	int rem = CALC_EOF(fd);

	switch (whence) {
	// lseek(2): The file offset is set to offset bytes.
	case SEEK_SET:
		if (offset < 0) {
			// err
			return 0;
		}

		if (offset > rem) {
			// err
			return 0;
		}

		// check if we can seek within our buffer
		if (fcbArray[fd].index + offset < CLUSTER_SIZE(vcb) ||
			fcbArray[fd].index + offset >= 0) {
			// xxx and that we don't pass EOF
		}

		fcbArray[fd].index = offset;

		// xxx handle buffer
		return offset;
	// The  file  offset  is  set to its current location plus offset bytes.
	case SEEK_CUR:
		if (offset > rem) {
			return 0;
		}

		// count can be negative here (to negative offset backwards) - make sure
		// it's a valid negative offset
		if (index + offset < 0) {
			return 0;
		}

		fcbArray[fd].index += offset;

		// xxx handle buffer

		break;
	// The file offset is set to the size  of  the  file  plus offset bytes.
	case SEEK_END:
		// xxx requires doing some weird buffer manipulation and disk
		// allocation

		return MFS_FAILURE;
	default:
		break;
	}

	INFO(MFS_FAILURE, "Unsupported whence");
}

/**
 * Exit routine for b_io.
 * @return 		ERR(Code, Msg)		MFS_FAILURE or MFS_SUCCESS
 * @note expects caller to call b_close on any allocated fds first.
 */
int b_exit() {
	// check if b_io was initialized first
	if (startup == OFF) {
		INFO(MFS_FAILURE, "B_io is not initialized -- system exiting...");
	}

	// set b_io state off
	if ((startup = OFF), startup != OFF) {
		ERR(MFS_FAILURE, "Startup did not flip to 0 upon exit.");
	}

	return MFS_SUCCESS;
}
