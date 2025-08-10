/**************************************************************
* GitHub-Name:: code-Wolfe, cheeto2003, agge3, kpowkitty
* Project:: Basic File System
*
* File:: rootfs.c
*
* Description:: Root Filesystem initialization
* and operation implementations.
*
**************************************************************/

#include "rootfs.h"
#include "api.h"
#include "freespace.h"
#include "macros.h"
#include "types.h"
#include "util.h"

#include <stdlib.h>
#include <string.h>

/* Global rootfs pointer */
DIRENT *rootfs = NULL;
DIRENT *cwd = NULL;
char *cwdstr = NULL;

int revalidate_globals(DIRENT **de) {
	if ((*de)[DOT].start_cluster == rootfs[DOT].start_cluster) {
		DPRINT("WARNING: de had stale rootfs reference");
		*de = rootfs;
		return MFS_FAILURE;
	} else if ((*de)[DOT].start_cluster == cwd[DOT].start_cluster) {
		DPRINT("WARNING: de had stale cwd reference");
		*de = cwd;
		return MFS_FAILURE;
	}
	return MFS_SUCCESS;
}

#define FREESPACE_WRITE

int read_rootfs(Context *ctx) {
	if (vcb == NULL) {
		ERR(MFS_FAILURE, "VCB is NULL during rootfs read");
	}

	if (ctx == NULL) {
		ERR(MFS_FAILURE, "Context is NULL during rootfs read");
	}

	if (ctx->data == NULL) {
		ERR(MFS_FAILURE, "Data buffer is NULL during rootfs read");
	}

	WORD cluster = ctx->cluster;
	DIRENT *dest = (DIRENT *)ctx->data;
	int offset = cluster * CLUSTER_SIZE(vcb);

	return read_cluster(cluster, dest + offset);
}

#ifndef FREESPACE_WRITE
int write_rootfs(void) {
	if (vcb == NULL) {
		ERR(MFS_FAILURE, "VCB is NULL during rootfs write");
	}

	if (rootfs == NULL) {
		ERR(MFS_FAILURE, "Rootfs is NULL during rootfs write");
	}

	if (fat == NULL) {
		ERR(MFS_FAILURE, "FAT is NULL during rootfs write");
	}

	// make our own chunk since rootfs manages itself
	Chunk *chunk = malloc(sizeof(Chunk));
	if (chunk == NULL) {
		ERR(MFS_FAILURE, "malloc failed");
	}

	WORD clusters[vcb->total_clusters];
	WORD cluster = ROOT_CLUSTER(vcb);
	DPRINT("rootfs start cluster: %d", cluster);
	int idx = 0;

	while (fat[cluster] != END_OF_FILE) {
		DPRINT("cluster: %d", cluster);
		DPRINT("idx: %d", idx);
		clusters[idx] = cluster;
		cluster++;
		idx++;
	}
	DPRINT("after while: cluster: %d", cluster);
	DPRINT("after while: idx: %d", idx);

	chunk->clusters = malloc(idx * sizeof(WORD));
	if (chunk->clusters == NULL) {
		free(chunk);
		ERR(MFS_FAILURE, "malloc failed");
	}

	for (int i = 0; i < idx; i++) {
		DPRINT("clusters[i]: %d", clusters[i]);
		DPRINT("idx: %d", i);
		chunk->clusters[i] = clusters[i];
	}

	// XXX potential index error here
	int rootsize =
		ROOT_SIZE(vcb) * vcb->sectors_per_cluster * vcb->bytes_per_sector;
	DPRINT("rootsize: %d", rootsize);
	chunk->size = rootsize;
	DPRINT("rootsize: %d", rootsize);

	chunk->buf = malloc(rootsize);
	if (chunk->buf == NULL) {
		ERR(MFS_FAILURE, "malloc failed");
	}
	memcpy(chunk->buf, rootfs, rootsize);

	// DDUMP(rootfs, rootsize, "rootfs");
	// DDUMP(chunk->buf, rootsize, "chunk->buf");

	free_commit(&chunk);

	return MFS_SUCCESS;
}
#else
int write_rootfs(void) {
	if (vcb == NULL) {
		ERR(MFS_FAILURE, "VCB is NULL during rootfs write");
	}

	if (rootfs == NULL) {
		ERR(MFS_FAILURE, "Rootfs is NULL during rootfs write");
	}

	if (fat == NULL) {
		ERR(MFS_FAILURE, "FAT is NULL during rootfs write");
	}

	// rootfs was already allocated in init_fat, so we can simply write to
	// rootfs' reserved allocation

	WORD start = DOWNCAST(ROOT_CLUSTER(vcb), WORD);
	if (start == INVALID_WORD) {
		ERR(MFS_FAILURE, "DOWNCAST failed");
	}

	int ret;
	if ((ret = write_data(start, rootfs, INVALID_WORD)), ret < 0) {
		ERR(ret, "write_data failed");
	}

	if (ret != (int)ROOT_SIZE(vcb)) {
		DPRINT("rootfs was resized! clusters: %d", ret);

		// xxx this is an old error. rootfs CAN GROW now, so we need a different
		// way of handling size!!!
		// ERR(MFS_FAILURE, "Data written does not match expected size");
	}

	// cwd is only written in fs_setcwd. cwd keeps its state in
	// memory and owns its write procedure; cwd is only written when cwd is
	// changed to a different cwd. However, in the case that we exit the
	// filesystem (when this is called), rootfs inherits ownership of cwd's
	// write procedure - just as it was responsible for initializing cwd. On
	// exit, rootfs writes cwd if cwd has been changed from rootfs (rootfs is
	// already written above).
	if (rootfs != cwd) {
		if ((ret = write_data(cwd[DOT].start_cluster, cwd, INVALID_WORD)),
			ret < 0) {
			ERR(ret, "write_data failed");
		}
	}

	return MFS_SUCCESS;
}
#endif

int init_cwd(void) {
	if (rootfs == NULL) {
		DPRINT("ROOTFS is NULL");
		ERR(MFS_FAILURE, "ROOTFS is NULL");
	}

	// cwd points to ROOTFS when we initialize.
	// WARNING: Be careful to not free ROOTFS when reallocating cwd, because we
	// have two pointers to ROOTFS here (rootfs and cwd).
	cwd = rootfs;
	// DDUMP(rootfs, rootfs[DOT].filesize, "rootfs");
	// DDUMP(cwd, cwd[DOT].filesize, "cwd");
	char *rootstr = "/";
	cwdstr = malloc((strlen(rootstr) + 1) * sizeof(char));
	if (cwdstr == NULL) {
		DPRINT("cwdstr failed");
		ERR(MFS_FAILURE, "malloc failed");
	}
	strcpy(cwdstr, rootstr);
	DPRINT("cwd: %s", cwdstr);

	return MFS_SUCCESS;
}

int init_rootfs(void) {
	if (vcb == NULL) {
		ERR(MFS_FAILURE, "ROOTFS: VCB is NULL.");
	}

	if (fat == NULL) {
		ERR(MFS_FAILURE, "ROOTFS: FAT is NULL.");
	}

	int rootsize = ROOT_SIZE(vcb) * vcb->bytes_per_sector;

	// This is an old filesystem - we read ROOTFS off disk:
	if (vcb->init == OLD_FS) {
		Context ctx;
		ctx.cluster = ROOT_CLUSTER(vcb);
		ctx.data = NULL;
		ctx.clusters = INVALID_WORD;
		rootsize = traverse_fat(NULL, &ctx) * CLUSTER_SIZE(vcb);
		rootfs = malloc(rootsize * sizeof(BYTE));
		if (rootfs == NULL) {
			ERR(MFS_FAILURE, "ROOTFS: malloc failed.");
		}

		DPRINT("Old ROOTFS entered");
		WORD start = ROOT_CLUSTER(vcb);
		DPRINT("ROOT_CLUSTER: %d", start);

		int ret;
		if ((ret = read_data(start, rootfs, INVALID_WORD)), ret < 0) {
			ERR(ret, "read_data failed");
		}

		if (ret != (int)ROOT_SIZE(vcb)) {
			DPRINT("rootfs was resized! clusters: %d", ret);

			// xxx this is an old error. rootfs CAN GROW now, so we need a
			// different way of handling size!!!
			// ERR(MFS_FAILURE, "Data read does not match expected size");
		}

		// xxx is there more to do here? like check if this a corrupted rootfs?
		// or is this fine?

		return init_cwd();
	}

	// This is a new filesystem - we create a new ROOTFS:
	DPRINT("New ROOTFS entered");

	Context wctx;
	// Initializing ROOTFS comes directly after the VCB and FAT. We use a
	// private function of freespace to find the next free cluster for ROOTFS -
	// before handing off all control to freespace (to have ROOTFS immediately
	// after the VCB and FAT on the logical filesystem).
	wctx.cluster = ROOT_CLUSTER(vcb);
	DPRINT("ROOT_CLUSTER: %d", wctx.cluster);
	wctx.data = NULL; // root name is NULL
	wctx.clusters = INVALID_WORD;

	// debug:
	DPRINT("ROOT_SIZE: %u", ROOT_SIZE(vcb));
	DPRINT("vcb->bytes_per_section: %d", vcb->bytes_per_sector);
	DPRINT("rootsize: %d", rootsize);

	/*
	 * $ stat -c %u /
	 * 0
	 */
	uid_t uid = 0;

	/*
	 * $ stat -c %g /
	 * 0
	 */
	gid_t gid = 0;

	/*
	 * $ stat -c %f /
	 * 41ed
	 */
	mode_t mode = 0x41ed;

	rootfs = createdir(&wctx, NULL, mode, uid, gid, rootsize);

	// after rootfs, we've successfully initialized a new filesystem
	vcb->init = OLD_FS;

	return init_cwd();
}

int destroy_rootfs(void) {
	if (cwdstr != NULL) {
		free(cwdstr);
		cwdstr = NULL;
	}
	// only free cwd if we no longer point to ROOTFS (as we initialized);
	// otherwise, rootfs frees ROOTFS and sets cwd to NULL.
	if (cwd != NULL && cwd != rootfs) {
		free(cwd);
		cwd = NULL;
	}
	if (rootfs != NULL) {
		free(rootfs);
		rootfs = NULL;
		cwd = NULL; // nop - already NULL if cwd freed itself.
	}
	return MFS_SUCCESS;
}
