/**************************************************************
* GitHub-Name:: code-Wolfe, cheeto2003, agge3, kpowkitty
* Project:: Basic File System
*
* File:: freespace.c
*
* Description:: Freespace manager implementation.
*
**************************************************************/

#include "freespace.h"
#include "api.h"
#include "fat.h"
#include "macros.h"
#include "types.h"
#include "util.h"

int read_data_helper(Context *ctx) {
	DPRINT("ENTER: read_data_helper");
	DPRINT("cluster: %d", ctx->cluster);
	int ret = read_cluster(ctx->cluster, ctx->data);
	// DDUMP(ctx->data, CLUSTER_SIZE(vcb), "ctx->data");
	ctx->data += CLUSTER_SIZE(vcb);
	return ret;
}

int read_data(WORD start, void *data, WORD clusters) {
	DPRINT("ENTER: read_data");

	// since data pointer is on the stack (it's an argument created on the
	// stack), the caller keeps a valid data pointer.

	Context ctx;
	ctx.cluster = start;
	ctx.data = data;
	ctx.clusters = clusters;

	DPRINT("ctx.cluster: %d", start);
	DPRINT("ctx.clusters: %d", clusters);

	assert(read_data_helper != NULL);
	return traverse_fat(read_data_helper, &ctx);
}

int write_data_helper(Context *ctx) {
	// DDUMP(fat, vcb->sectors_per_fat * vcb->bytes_per_sector, "fat");
	// DDUMP(ctx->data, CLUSTER_SIZE(vcb), "ctx->data");

	int ret = write_cluster(ctx->cluster, ctx->data);
	ctx->data += CLUSTER_SIZE(vcb);
	return ret;
}

int write_data(WORD start, void *data, WORD clusters) {
	// since data pointer is on the stack (it's an argument created on the
	// stack), the caller keeps a valid data pointer.

	Context ctx;
	ctx.cluster = start;
	ctx.data = data;
	ctx.clusters = clusters;

	return traverse_fat(write_data_helper, &ctx);
}

int free_shrink(WORD start, DWORD bytes) {
	Context ctx;
	ctx.cluster = start;
	ctx.data = NULL;
	ctx.clusters = INVALID_WORD;

	int count = traverse_fat(NULL, &ctx);
	DPRINT("clusters: %d", count);
	if (count < 0) {
		ERR(count, "traverse_fat failed");
	} else if (count == 0) {
		return MFS_SUCCESS; // nothing to shrink
	}

	WORD old_clusters = BYTES_TO_CLUSTERS(vcb, bytes);
	WORD count_word = DOWNCAST(count, WORD);
	if (count_word == MAX_WORD) {
		ERR(MFS_FAILURE, "DOWNCAST failed");
	}

	if (old_clusters <= count) {
		return MFS_SUCCESS; // already shrunk
	}

	// need the cluster start to start releasing at
	count_word = old_clusters - count_word;

	return free_release(start + count);
}

Chunk *free_grow(WORD start, DWORD bytes) {
	// Setup Context to traverse_fat with. In this case we only need start
	// cluster because we're simply going to use traverse_fat to count the
	// amount of clusters in the currently allocated FAT chain.
	Context ctx;
	ctx.cluster = start;
	ctx.data = NULL;
	ctx.clusters = INVALID_WORD;

	// traverse_fat and count the amount of clusters in the currently allocated
	// FAT chain.
	int count = traverse_fat(NULL, &ctx);
	DPRINT("clusters: %d", count);
	// if count is <0, then we received an error code; we log the failure and
	// return we didn't grow
	if (count < 0) {
		DPRINT("count: %d", count);
		ERR(NULL, "traverse_fat failed");
	} else if (count == 0) {
		// no message: in this case, caller either gets a Chunk or doesn't. They
		// handle whether it's NULL or not.
		DPRINT("count is zero");
		return NULL; // nothing to grow
	}

	// DOWNCAST to our low-level API types after checking for errors.
	WORD count_word = DOWNCAST(count, WORD);
	if (count_word == MAX_WORD) {
		WARN(NULL, "DOWNCAST failed");
	}
	DPRINT("cound_word: %d", count_word);

	// we always expect our previous FAT chain to terminate correctly
	DPRINT("fat[%d]: %d", ctx.cluster, fat[ctx.cluster]);
	assert(fat[ctx.cluster] == END_OF_FILE);
	DPRINT("PASSED assertion");

	// get how many clusters are needed and check if caller already has enough
	// allocated
	WORD needed = BYTES_TO_CLUSTERS(vcb, bytes);
	DPRINT("needed=%d", needed);
	if (count_word >= needed) {
		// no message: in this case, caller either gets a Chunk or doesn't. They
		// handle whether it's NULL or not.
		return NULL;
	}

	// We allocate a Chunk from freespace (free_alloc takes our public size
	// API).
	DPRINT("count_word: %d", count_word);
	DPRINT("needed: %d", needed);
	DPRINT("CLUSTER_SIZE: %d", CLUSTER_SIZE(vcb));
	ull_t size = (ull_t)((needed - count_word) * CLUSTER_SIZE(vcb));
	DPRINT("size: %llu", size);
	Chunk *chunk = free_alloc(&size, NULL);
	if (chunk == NULL) {
		DPRINT("Entered: Chunk is NULL");
		ERR(NULL, "free_alloc failed");
	}

	// If freespace size is not at least one, we log the failure and just give a
	// NULL Chunk.
	if (size > 0 && chunk->size < 1) {
		DPRINT("Entered: Not enough freespace");
		destroy_chunk(&chunk);
		ERR(NULL, "Cannot grow: Not enough freespace");
	}

	/** @post Caller is responsible for referring to size of Chunk for the size
	 * of their write buffer. It will be at least one byte. */

	// reassign END_OF_FILE to start of new allocation
	fat[ctx.cluster] = chunk->clusters[0];
	DPRINT("fat[%d]: %d", ctx.cluster, chunk->clusters[0]);
#ifdef DEBUG
	if (fat[chunk->clusters[0]] < FREE_CLUSTER) {
		DPRINT("fat[%d]: %d", chunk->clusters[0], fat[chunk->clusters[0]]);
	}
#endif

	assert(chunk->size != 0);

	return chunk; // caller gets valid Chunk
}

int find_clusters(WORD *clusters, WORD num) {
	// find out the size first
	int idx = 0;
	while (idx < num) {
		WORD cluster = free_next();
		if (cluster >= END_OF_FILE) {
			break; // no more free clusters
		}
		clusters[idx++] = cluster;

		// DPRINT("Stuck in loop");
	}

	// DPRINT("fat pointer: %p", (void *)fat);
	// DDUMP(fat, vcb->sectors_per_fat * vcb->bytes_per_sector, "fat");

	if (idx == 0) {
		DPRINT("Entered: idx is zero");
		// xxx this is important info -- how do we want to handle it?
		return MFS_FAILURE;
	}

	DPRINT("find clusters exited: %d", idx);

	return idx;
}

Chunk *free_alloc(ull_t *size, ull_t *saveptr) {
	if (vcb == NULL) {
		ERR(NULL, "VCB is NULL.");
	}

	if (size != NULL && *size > 0) {
		// xxx maybe we make sure saveptr isn't being used first?
		saveptr = size;
	} else if (saveptr != NULL && *saveptr > 0) {
		// increment saveptr by power of two
		// xxx WE CAN OVERFLOW HERE, GUARD OVERFLOW
		*saveptr = *saveptr << 1;
		DPRINT("saveptr after grow: %llu", *saveptr);
	} else {
		// We start with X blocks.
		// xxx 1 block, but can be changed to be a better default allocation
		// unit
		// xxx this is LIKELY a NULL dereference - needs to be confirmed this is
		// handled correctly
		*saveptr = CLUSTER_SIZE(vcb);
	}

	// our maximum file size is a DWORD
	// file size is SAFE to downcast from here on, without additional checks
	if (*saveptr >= MAX_DWORD) {
		ERR(NULL, "File size exceeds maximum file size");
	}

	Chunk *chunk = malloc(sizeof(Chunk));
	if (chunk == NULL) {
		ERR(NULL, "free_alloc: malloc failed.");
	}

	// find size first
	WORD clusters[DATA_SIZE(vcb)];
	ull_t num = BYTES_TO_CLUSTERS(vcb, *saveptr);
	assert(/*num >= 0 &&*/ num <= MAX_WORD); // never downcast unsafely
	WORD num_word = (WORD)num;

	// find free clusters next
	int idx;
	if ((idx = find_clusters(clusters, num_word)), idx == MFS_FAILURE) {
		DPRINT("find_clusters failed: %d", idx);
		destroy_chunk(&chunk);
		WARN(NULL, "FAT: No more free space.");
	}
	DPRINT("End: free_clusters");

	// buffer size is always rounded up to the next cluster, because we commit
	// buffers in clusters.
	DWORD bufsize = idx * CLUSTER_SIZE(vcb);

	// then allocate the clusters array. we store size in the Chunk structure
	chunk->size = (DWORD)(bufsize);
	chunk->clusters = malloc(idx * sizeof(WORD));
	if (chunk->clusters == NULL) {
		destroy_chunk(&chunk);
		ERR(NULL, "free_alloc: malloc failed.");
	}

	// copy the clusters over. we do it this way because we'd rather store with
	// an array and size than a vector. this loop is easily optimized by the
	// compiler.
	for (int i = 0; i < idx; i++) {
		chunk->clusters[i] = clusters[i];
	}

	// We need to calloc(3) here because we may write unitialized data to disk;
	// we want that null space to be zeroes, so we don't inadvertantly write
	// garbage (i.e., with (malloc(3)).
	chunk->buf = calloc(bufsize, sizeof(BYTE));
	if (chunk->buf == NULL) {
		destroy_chunk(&chunk);
		ERR(NULL, "free_alloc: calloc failed.");
	}

	DPRINT("Chunk created successfully");
	DPRINT("start_cluster: %d", chunk->clusters[0]);
	DPRINT("size: %d", chunk->size);

	return chunk;
}

int write_chunk(Chunk *chunk) {
	// error check that we have a correct starting state
	if (chunk == NULL || chunk->clusters == NULL || chunk->buf == NULL) {
		WARN(MFS_FAILURE,
			 "write_chunk: Attempted write with a bad chunk discarded.");
	}

	// set up the parameters for an LBA call and cast them to the correct type
	// for LBA's interface
	uint64_t start = (uint64_t)chunk->clusters[0];
	uint64_t lba_pos = (uint64_t)ROOT_START(vcb) + start;
	uint64_t lba_count = (uint64_t)chunk->size;

	// confirm we have a valid LBA call and return {errcode, log_msg} if not
	if (LBAwrite(chunk->buf, lba_count, lba_pos) != lba_count) {
		ERR(MFS_FAILURE, "LBA write failure.");
	}

	// passed LBA guard - successful write
	return MFS_SUCCESS;
}

int free_commit(Chunk **chunk) {
	// confirm correct starting state and return {err, log_msg} if not.
	DPRINT("Entered");
	if (chunk == NULL || *chunk == NULL) {
		INFO(MFS_FAILURE, "free_commit: Attempted NULL chunk commit");
	}
	if ((*chunk)->size == 0) {
		// xxx is free correct?
		destroy_chunk(chunk);
		INFO(MFS_FAILURE, "free_commit: Attempted 0 size chunk commit");
	}
	if ((*chunk)->buf == NULL || (*chunk)->clusters == NULL) {
		// xxx is free correct?
		destroy_chunk(chunk);
		INFO(MFS_FAILURE, "free_commit: Attempted bad chunk commit");
	}

#ifdef DEBUG
	DPRINT("Passed error");
	DPRINT("chunk->size: %d", (*chunk)->size);

	// debug to see if this chunk size is larger than one cluster, and we need
	// to traverse fat
	if ((*chunk)->size > CLUSTER_SIZE(vcb)) {
		DPRINT("bufidx: 512: %d", (*chunk)->buf[CLUSTER_SIZE(vcb)]);
	}
#endif

	// setup variables for traversing FAT and marking RESERVED_CLUSTER as now
	// taken.
	DWORD size = BYTES_TO_CLUSTERS(vcb, (*chunk)->size);
	DPRINT("size: %d", size);
	int idx = 0;
	int bufidx = 0;
	int eof = 0;
	DPRINT("free_commit: initial eof=%d", eof);

	// sliding window technique.
	WORD cluster = (*chunk)->clusters[idx];

	// Edge case: size is 1
	if (size == 1) {
		fat[cluster] = END_OF_FILE;
		// DDUMP((*chunk)->buf + bufidx, CLUSTER_SIZE(vcb), "write_cluster
		// buf");
		write_cluster(cluster, (*chunk)->buf);
		destroy_chunk(chunk);
		return MFS_SUCCESS;
	}

	// for each cluster in Chunk, mark it's next in the FAT (should currently be
	// RESERVED_CLUSTER at this point) and write to disk.
	DPRINT("size: %d", size);
	while ((DWORD)idx < size) {
		DPRINT("idx: %d", idx);
		DPRINT("bufidx: %d", bufidx);
		DPRINT("cluster: %d", cluster);

		// first, write the current cluster
		// DDUMP((*chunk)->buf + bufidx, CLUSTER_SIZE(vcb), "write_cluster
		// buf");
		write_cluster(cluster, (*chunk)->buf + bufidx);

		// increment buffer by cluster size (we always write in clusters)
		bufidx += CLUSTER_SIZE(vcb);

		// increment index for next iteration
		idx++;

		// guard on whether we're at end or not. if we're not, we'll get next;
		// if we are, we'll set our idx to END_OF_FILE
		if ((DWORD)idx < size) {
			WORD next = (*chunk)->clusters[idx];
			DPRINT("next: %d", next);

			// assign next fat index and set cluster to next
			fat[cluster] = next;
			DPRINT("FAT cluster key: %d", cluster);
			DPRINT("FAT cluster value: %d", next);
			cluster = next;
			// we've reached END_OF_FILE and we'll terminate the current key.
			// Recall: it was written, so we have data on the last key, but it
			// points to a terminator (meaning there's no data after this).
		} else {
			DPRINT("Reached END_OF_FILE");
			DPRINT("END_OF_FILE: idx: %d", idx);
			DPRINT("END_OF_FILE: bufidx: %d", bufidx);
			DPRINT("END_OF_FILE: cluster: %d", cluster);
			fat[cluster] = END_OF_FILE;
		}
	}

	// handle any extra clusters we reserved that the caller marked they didn't
	// need.
	// XXX Invalid read address san
	/*while ((*chunk)->clusters[idx] == RESERVED_CLUSTER) {
		(*chunk)->clusters[idx++] = FREE_CLUSTER;
	}*/

	// Cleanup:
	destroy_chunk(chunk);

	return MFS_SUCCESS;
}

int free_next() {
	// error check that we have a correct starting state
	if (vcb == NULL) {
		ERR(MFS_FAILURE, "free_next: VCB NULL");
	}
	if (fat == NULL) {
		ERR(MFS_FAILURE, "free_next: FAT NULL");
	}

	// get total amount of clusters this filesystem has from VCB and confirm we
	// don't have a size 0 filesystem.
	WORD total = vcb->total_clusters;
	if (total < 1) {
		WARN(MFS_FAILURE, "free_next: 0 size filesystem");
	}

	// iterate one-by-one until we find a FREE_CLUSTER. Mark as RESERVED_CLUSTER
	// since it's now owned by the caller of this function.
	for (WORD i = 0; i < total; i++) {
		if (fat[i] == FREE_CLUSTER) {
			DPRINT("FREE_CLUSTER: %d", i);
			fat[i] = RESERVED_CLUSTER;
			DPRINT("FREE_CLUSTER is now RESERVED_CLUSTER: %d", i);
			return i;
		}
	}

	return END_OF_FILE; // no clusters found
}

int free_release_function(Context *ctx) {
	// get cluster from Context
	WORD cluster = ctx->cluster;

	// set cluster to FREE_CLUSTER. FREE_CLUSTER means the cluster is now able
	// to be allocated again; data on disk doesn't matter, because we have no
	// lookup through the FAT and we'll simply overwrite the data.
	// XXX We need to be careful to make sure we don't read invalid data before
	// overwriting elsewhere.
	fat[cluster] = FREE_CLUSTER;

	// return success. There's nothing that go wrong in this function since
	// we're already inside the traverse_fat callback that does error checking
	// that this cluster is a valid index into the FAT.
	return MFS_SUCCESS;
}

int free_release(WORD cluster) {
	// error check that we have a correct starting state
	if (vcb == NULL) {
		DPRINT("vcb was NULL.");
		ERR(MFS_FAILURE, "free_release: VCB NULL");
	}
	if (fat == NULL) {
		DPRINT("fat was NULL.");
		ERR(MFS_FAILURE, "free_release: FAT NULL");
	}

	// check if cluster is valid and return success if nothing to release
	if (cluster == FREE_CLUSTER || cluster == BAD_SECTOR ||
		cluster >= END_OF_FILE) {
		return MFS_SUCCESS; // Already free or invalid
	}

	// setup Context for traverse_fat callback
	Context ctx;
	ctx.cluster = cluster;
	ctx.data = NULL;
	ctx.clusters = INVALID_WORD;

	// traverse fat chain and free each cluster with helper callback
	int result = traverse_fat(free_release_function, &ctx);
	// we should always traverse atleast 1 cluster
	if (result < 1) {
		return result;
	}

	// XXX CONFIRM MFS_SUCCESS IS CORRECT HERE.
	return MFS_SUCCESS;
}

int destroy_chunk(Chunk **chunk) {
	// don't entry destruction if already NULL
	if (chunk != NULL && *chunk != NULL) {
		// don't free clusters array if already NULL
		if ((*chunk)->clusters != NULL) {
			free((*chunk)->clusters);
			// set to NULL to guarantee segfault upon access
			(*chunk)->clusters = NULL;
		}

		// don't free buffer if already NULL
		if ((*chunk)->buf != NULL) {
			free((*chunk)->buf);
			// set to NULL to guarantee segfault upon access
			(*chunk)->buf = NULL;
		}

		free(*chunk);
		// set to NULL to guarantee segfault upon access
		*chunk = NULL;
	}

	return MFS_SUCCESS;
}
