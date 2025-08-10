/**************************************************************
* GitHub-Name:: code-Wolfe, cheeto2003, agge3, kpowkitty
* Project:: Basic File System
*
* File:: test.c
*
* Description:: Test suite implementation.
*
**************************************************************/

#include "test.h"
#include "api.h"
#include "b_io.h"
#include "fat.h"
#include "freespace.h"
#include "fsshell.h"
#include "macros.h"
#include "mfs.h"
#include "path.h"
#include "rootfs.h"
#include "types.h"
#include "util.h"
#include "vcb.h"

#include "external/fsLow.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define ROOTFS_DUMP

#define TEST_SETUP(str, ret)                                                   \
	do {                                                                       \
		printf("[TEST] SETUP: %s\n", (str));                                   \
                                                                               \
		const char *filename = "myfs";                                         \
		uint64_t blksize = 512;                                                \
		uint64_t volsize = 5242880;                                            \
                                                                               \
		(ret) = startPartitionSystem((char *)filename, &volsize, &blksize);    \
		printf("Opened %s, Volume Size: %llu;  BlockSize: %llu; Return %d\n",  \
			   filename, (ull_t)volsize, (ull_t)blksize, (ret));               \
                                                                               \
		if ((ret) != PART_NOERROR) {                                           \
			printf("Start Partition Failed:  %d\n", ret);                      \
			return (ret);                                                      \
		}                                                                      \
                                                                               \
		uint64_t blknum = (volsize + blksize - 1) / blksize;                   \
		(ret) = initFileSystem(blknum, blksize);                               \
	} while (0)

#define TEST_TEARDOWN(str, ret)                                                \
	do {                                                                       \
		printf("[TEST] TEARDOWN: %s\n", (str));                                \
                                                                               \
		exitFileSystem();                                                      \
	} while (0)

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
			ERR((errcode), "Parent directory is NULL");                        \
		}                                                                      \
	} while (0)

int TEST_Init(void) {
	const char *filename = "myfs";
	uint64_t blksize = 512;
	uint64_t volsize = 5242880; // 5M

	int ret = startPartitionSystem((char *)filename, &volsize, &blksize);
	printf("Opened %s, Volume Size: %llu;  BlockSize: %llu; Return %d\n",
		   filename, (ull_t)volsize, (ull_t)blksize, ret);

	if (ret != PART_NOERROR) {
		printf("Start Partition Failed:  %d\n", ret);
		return ret;
	}

	// xxx init code will go in initFileSystem
	// ret = initFileSystem (volumeSize / blockSize, blockSize);
	// init BEGIN

	// blocks = (bytes + block_size - 1) / block_size
	uint64_t blknum = (volsize + blksize - 1) / blksize;
	initFileSystem(blknum, blksize);

	exitFileSystem();

	ret = closePartitionSystem();

	return ret;
}

int TEST_Freespace(void) {
	const char *filename = "myfs";
	uint64_t blksize = 512;
	uint64_t volsize = 5242880; // 5M

	int ret = startPartitionSystem((char *)filename, &volsize, &blksize);
	printf("Opened %s, Volume Size: %llu;  BlockSize: %llu; Return %d\n",
		   filename, (ull_t)volsize, (ull_t)blksize, ret);

	if (ret != PART_NOERROR) {
		printf("Start Partition Failed:  %d\n", ret);
		return ret;
	}

	// xxx init code will go in initFileSystem
	// ret = initFileSystem (volumeSize / blockSize, blockSize);
	// init BEGIN

	// blocks = (bytes + block_size - 1) / block_size
	uint64_t blknum = (volsize + blksize - 1) / blksize;
	ret = initFileSystem(blknum, blksize);

	ull_t size = CLUSTER_SIZE(vcb) * 8;
	Chunk *chunk = free_alloc(&size, NULL);
	assert(chunk->size > 0);
	assert(sizeof(DWORD) == sizeof(chunk->size));
	DPRINT("chunk->size: %d", chunk->size);

	chunk->buf[0] = 'T';
	chunk->buf[1] = 'E';
	chunk->buf[2] = 'S';
	chunk->buf[3] = 'T';

	for (WORD i = 4; i < size - 1; i++) {
		chunk->buf[i] = 'e'; // character that doesn't get garbled in a
							 // hexdump
	}

	chunk->buf[size - 2] = 'E'; // end of chunk

	free_commit(&chunk);
	assert(chunk == NULL);

	ull_t saveptr;
	Chunk *chunk2 = free_alloc(NULL, &saveptr);
	ull_t expect = CLUSTER_SIZE(vcb);
	DPRINT("expect: %llu", expect);
	DPRINT("saveptr: %llu", saveptr);
	assert(saveptr == expect);
	assert(chunk2->size == CLUSTER_SIZE(vcb));
	free_commit(&chunk2);
	assert(chunk2 == NULL);

	chunk2 = free_alloc(NULL, &saveptr);
	expect = expect << 1;
	DPRINT("expect: %llu", expect);
	DPRINT("saveptr: %llu", saveptr);
	assert(saveptr == expect);
	assert(chunk2->size == expect);
	free_commit(&chunk2);
	assert(chunk2 == NULL);

	saveptr = (ull_t)MAX_DWORD + 1;
	DPRINT("saveptr: %llu", saveptr);
	chunk2 = free_alloc(NULL, &saveptr);
	assert(chunk2 == NULL);

	WORD clusters[DATA_SIZE(vcb)];
	int num = 5;
	int idx = find_clusters(clusters, num);
	assert(idx == num);

	exitFileSystem();

	ret = closePartitionSystem();

	return ret;
}

int TEST_Dirent(void) {
	DPRINT("sizeof(DIRENT): %zu", sizeof(DIRENT));
	assert(sizeof(DIRENT) == 256);

	return 0;
}

int TEST_Mkdir(void) {
	int ret;
	TEST_SETUP("TEST_mkdir", ret);

	int offset = sizeof(DIRENT);
	assert(offset == 256);
	int count = 0;
	int dterm = CREATEDIR_SIZE;

	// ROOTFS:
	TPRINT("rootfs dot filename: %s", rootfs[DOT].filename);
	assert(strncmp((const char *)rootfs[DOT].filename, ".", 1) == 0);
	assert(strncmp((const char *)cwd[DOT].filename, ".", 1) == 0);
	count++;
	assert(strncmp((const char *)rootfs[DOT_DOT].filename, "..", 2) == 0);
	assert(strncmp((const char *)cwd[DOT_DOT].filename, "..", 2) == 0);
	count++;
	assert(rootfs[dterm].filename[0] == (BYTE)DIR_TERMINATE);
	assert(cwd[dterm].filename[0] == (BYTE)DIR_TERMINATE);

	// /test:
	fs_mkdir("/test", 0);

	int rootsize =
		ROOT_SIZE(vcb) * vcb->sectors_per_cluster * vcb->bytes_per_sector;
	DDUMP(rootfs, rootsize, "rootfs");

	TPRINT("rootfs[%d].filename: %s", count, rootfs[count].filename);
	assert(strncmp((const char *)rootfs[count].filename, "test", 4) == 0);
	assert((BYTE)(rootfs[count + 1].filename[0]) == (BYTE)DIR_TERMINATE);

	fs_setcwd("/test");

	int test_len = strlen("/test");
	char *pathname = malloc((test_len + 1) * sizeof(const char));
	if (pathname == NULL) {
		ERR(MFS_FAILURE, "malloc failed");
	}
	strcpy(pathname, "/test");
	char *getcwd_ret = fs_getcwd(pathname, test_len);
	TPRINT("test_len: %d", test_len);
	TPRINT("pathname: %s", pathname);
	TPRINT("getcwd_ret: %s", getcwd_ret);

	assert(cwd != rootfs);
	DDUMP(cwd, cwd[DOT].filesize, "cwd");

	assert(strncmp((const char *)cwd[DOT].filename, ".", 1) == 0);
	assert(strncmp((const char *)cwd[DOT_DOT].filename, "..", 2) == 0);
	DPRINT("dterm: %d", dterm);
	DPRINT("DOT_DOT + 1: %d", DOT_DOT + 1);
	assert(cwd[dterm].filename[0] == (BYTE)DIR_TERMINATE);

	fs_setcwd("/");
	assert(strncmp((const char *)cwd[DOT].filename, ".", 1) == 0);
	assert(strncmp((const char *)cwd[DOT_DOT].filename, "..", 2) == 0);
	assert(strncmp((const char *)cwd[count].filename, "test", 4) == 0);
	assert(cwd[count + 1].filename[0] == (BYTE)DIR_TERMINATE);
	TPRINT("PASSED fs_mkdir(\"/test\", 0)");

	// /test/foo:
	fs_mkdir("/test/foo", 0);
	fs_setcwd("/test");
	DDUMP(cwd, cwd[DOT].filesize, "cwd");

	assert(strncmp((const char *)cwd[DOT].filename, ".", 1) == 0);
	assert(strncmp((const char *)cwd[DOT_DOT].filename, "..", 2) == 0);
	assert(strncmp((const char *)cwd[DOT_DOT + 1].filename, "foo", 3) == 0);
	assert(cwd[DOT_DOT + 2].filename[0] == (BYTE)DIR_TERMINATE);

	fs_setcwd("/test/foo");
	DDUMP(cwd, cwd[DOT].filesize, "cwd");

	assert(strncmp((const char *)cwd[DOT].filename, ".", 1) == 0);
	assert(strncmp((const char *)cwd[DOT_DOT].filename, "..", 2) == 0);
	assert(cwd[dterm].filename[0] == (BYTE)DIR_TERMINATE);

	fs_setcwd("/");
	assert(strncmp((const char *)cwd[DOT].filename, ".", 1) == 0);
	assert(strncmp((const char *)cwd[DOT_DOT].filename, "..", 2) == 0);
	assert(strncmp((const char *)cwd[count].filename, "test", 4) == 0);
	assert(cwd[count + 1].filename[0] == (BYTE)DIR_TERMINATE);
	TPRINT("PASSED fs_mkdir(\"/test/foo\", 0)");

	// /bar:
	fs_mkdir("/bar", 0);
	count++;
	assert(strncmp((const char *)rootfs[count].filename, "bar", 3) == 0);
	assert(rootfs[count + 1].filename[0] == (BYTE)DIR_TERMINATE);

	fs_setcwd("/bar");
	assert(strncmp((const char *)cwd[DOT].filename, ".", 1) == 0);
	assert(strncmp((const char *)cwd[DOT_DOT].filename, "..", 2) == 0);
	assert(cwd[dterm].filename[0] == (BYTE)DIR_TERMINATE);

	fs_setcwd("/");
	assert(strncmp((const char *)cwd[DOT].filename, ".", 1) == 0);
	assert(strncmp((const char *)cwd[DOT_DOT].filename, "..", 2) == 0);
	assert(strncmp((const char *)cwd[count].filename, "bar", 3) == 0);
	assert(cwd[count + 1].filename[0] == (BYTE)DIR_TERMINATE);
	TPRINT("PASSED fs_mkdir(\"/bar\", 0)");

	free(pathname); // pathname for cwdstr

	TEST_TEARDOWN("TEST_mkdir", ret);
	return ret;
}

int TEST_ParsePath(void) {
	int ret;
	TEST_SETUP("TEST_ParsePath", ret);

	fs_mkdir("/test", 0);

	TEST_TEARDOWN("TEST_ParsePath", ret);
	return 0;
}

void try_cleancwd(char *path, int size, char *expected) {
	TPRINT("Starting fs_cleancwd(%s, %d)...", path, size);
	char *clean = fs_cleancwd(path, size);
	if (clean == NULL) {
		DPRINT("clean was NULL for path: \"%s\".", path);
	}
	int clean_size = strlen(clean);
	DPRINT("strlen(clean) after fs_cleancwd: %d.", clean_size);
	assert(strcmp(clean, expected) == 0);
	TPRINT("PASSED fs_cleancwd(\"%s\"), result: \"%s\".", path, clean);

	if (clean != path) {
		free(clean);
	}
}

int TEST_CleanCWD(void) {
	int ret;
	TEST_SETUP("TEST_CleanCWD", ret);

	int path_max = 1000;
	char path[path_max];
	strcpy(path, "/");
	int size = strlen(path);
	int clean_size = 0;
	DPRINT("TEST_CleanCWD: clean_size initialized to %d", clean_size);
	char *expected;
	char *test_path;

	DPRINT("Testing path: \"%s\".", path);
	DPRINT("strlen(path) before fs_cleancwd: %d.", size);
	expected = "/";
	try_cleancwd(path, size, expected);

	test_path = "/test";
	expected = "/test/";
	strcpy(path, test_path);
	size = strlen(path);

	DPRINT("Testing path: \"%s\".", path);
	DPRINT("strlen(path) before fs_cleancwd: %d.", size);

	try_cleancwd(path, size, expected);

	expected = ".";
	strcpy(path, expected);
	size = strlen(path);

	DPRINT("Testing path: \"%s\".", path);
	DPRINT("strlen(path) before fs_cleancwd: %d.", size);

	try_cleancwd(path, size, expected);

	expected = "..";
	strcpy(path, expected);
	size = strlen(path);

	DPRINT("Testing path: \"%s\".", path);
	DPRINT("strlen(path) before fs_cleancwd: %d.", size);

	try_cleancwd(path, size, expected);

	test_path = "/this/is/a/test";
	expected = "/this/is/a/test/";
	strcpy(path, test_path);
	size = strlen(path);

	DPRINT("Testing path: \"%s\".", path);
	DPRINT("strlen(path) before fs_cleancwd: %d.", size);

	try_cleancwd(path, size, expected);

	test_path = "/this/./is/../is/../is/a/././../a/test";
	expected = "/this/is/a/test/";
	strcpy(path, test_path);
	size = strlen(path);

	DPRINT("Testing path: \"%s\".", path);
	DPRINT("strlen(path) before fs_cleancwd: %d.", size);

	try_cleancwd(path, size, expected);

	test_path = "/what/../../../what/if/../../../../what/if/we/../../../../"
				"what/if/we/go/negative";
	expected = "/what/if/we/go/negative/";
	strcpy(path, test_path);
	size = strlen(path);

	DPRINT("Testing path: \"%s\".", path);
	DPRINT("strlen(path) before fs_cleancwd: %d.", size);

	try_cleancwd(path, size, expected);

	test_path = "/lets/../go/../negative/../../../.././././.";
	expected = "/";
	strcpy(path, test_path);
	size = strlen(path);

	DPRINT("Testing path: \"%s\".", path);
	DPRINT("strlen(path) before fs_cleancwd: %d.", size);

	try_cleancwd(path, size, expected);

	TEST_TEARDOWN("TEST_CleanCWD", ret);
	return ret;
}

int try_reclen(char *dir) {
	// already used within other functions and malloc not needed here
	// only causes mem leaks
	//  struct fs_diriteminfo *testdii = malloc(sizeof(struct fs_diriteminfo));
	//  if (testdii == NULL) {
	//  	ERR(MFS_FAILURE, "Failed to malloc testdii.");
	//  }

	// fdDir *testdir = malloc(sizeof(fdDir));
	// if (testdir == NULL) {
	// 	ERR(MFS_FAILURE, "Failed to malloc testdir.");
	// }

	TPRINT("Trying fs_mkdir(%s)...", dir);
	if (fs_mkdir(dir, 0) != 0) {
		DPRINT("Failed to fs_mkdir(%s).", dir);
		return MFS_FAILURE;
	}

	TPRINT("Successful fs_mkdir(%s).", dir);

	TPRINT("Trying fs_opendir(%s)...", dir);
	fdDir *testdir = fs_opendir(dir);
	if (testdir == NULL) {
		ERR(MFS_FAILURE, "Failed to open directory.");
	}

	TPRINT("Successful fs_opendir(%s).", dir);

	TPRINT("Trying fs_readdir(%s)...", dir);
	struct fs_diriteminfo *testdii = fs_readdir(testdir);
	if (testdii == NULL) {
		fs_closedir(testdir);
		ERR(MFS_FAILURE, "Failed to read directory.");
	}

	// Test that testdii has the correct file
	assert(strcmp(testdii->d_name, dir));

	TPRINT("testdii->d_name passed.");

	// Test that testdir has dii now
	assert(strcmp(testdir->di->d_name, dir));

	TPRINT("testdir->di->d_name == dir passed.");

	// Test that testdir is actually POINTING to dii
	assert(testdir->di == testdii);

	TPRINT("testdir->di == testdii passed.");

	TPRINT("Successful fs_readdir(%s).", dir);

	fs_closedir(testdir);
	TPRINT("Successful try_reclen(%s). Leaving function...", dir);
	return MFS_SUCCESS;
}

int TEST_DirUpdate(void) {
	int ret;
	char *dir;
	TEST_SETUP("TEST_DirUpdate", ret);

	TPRINT("Setting up directories...");

	dir = "/test";

	if ((ret = try_reclen(dir)), ret != MFS_SUCCESS) {
		TEST_TEARDOWN("TEST_RecLen", ret);
		ERR(ret, "try_reclen() failed. Test exiting...");
	}

	dir = "/test/foo";

	if ((ret = try_reclen(dir)), ret != MFS_SUCCESS) {
		TEST_TEARDOWN("TEST_RecLen", ret);
		ERR(ret, "try_reclen() failed. Test exiting...");
	}

	dir = "/test/foo/bar";

	if ((ret = try_reclen(dir)), ret != MFS_SUCCESS) {
		TEST_TEARDOWN("TEST_RecLen", ret);
		ERR(ret, "try_reclen() failed. Test exiting...");
	}

	char *fpath = "/my_file";
	char *fname = "my_file";
	mode_t flag = O_RDWR;
	size_t size = 100;
	DPRINT("TEST at line 511: size initialized to %zu", size);
	// Now let's actually do it the proper way the system would do it...
	TPRINT("Trying to create \"%s\" with fh_touch...", fname);
	int len = strlen(fname);

	PathInfo *path_info;
	PARSE_PATH_CHECK(fpath, path_info, MFS_FAILURE);

	if (path_info->last_element == NULL) {
		TPRINT("File already exists. Exiting test...");
		destroy_path_info(&path_info);
		TEST_TEARDOWN("TEST_B_io", MFS_FAILURE);
		INFO(MFS_FAILURE, "File already exists.");
	}

	if (path_info->index != MFS_NOT_FOUND) {
		TPRINT("File already exists. Exiting test...");
		destroy_path_info(&path_info);
		TEST_TEARDOWN("TEST_B_io", MFS_FAILURE);
		INFO(MFS_FAILURE, "File already exists.");
	}

	int idx;
	if ((idx = fh_touch(path_info)), idx < 0) {
		destroy_path_info(&path_info);
		TPRINT("Failed to fh_touch(%s). Exiting test...", fname);
		TEST_TEARDOWN("TEST_DirUpdate", idx);
		ERR(idx, "Failed to fh_touch().");
	}

	// The newly created file should either be at idx or `reclen - 1`
	assert(idx == path_info->parent_dir->reclen - 1);
	destroy_path_info(&path_info);

	TPRINT("Testing GetFileInfo.");

	PathInfo *pi = fh_path_info(fpath, flag);
	DIRENT *de = &pi->parent_dir[pi->index];

	DPRINT("de->filename: %s", de->filename);
	DPRINT("fname: %s", fname);
	DPRINT("len: %d", len);

	assert(strncmp((const char *)de->filename, fname, len) == 0);
	assert(de->flags == flag);

	TPRINT("Testing fh_create().");

	DWORD fsize = de->filesize;
	DPRINT("de->filesize: %d", fsize);
	if ((ret = fh_create(de, fsize)), ret != MFS_SUCCESS) {
		TPRINT("Failed to fh_create(%s). Exiting test...", de->filename);
		destroy_path_info(&path_info);
		TEST_TEARDOWN("TEST_B_io", ret);
		ERR(ret, "Failed to fh_touch().");
	}

	TPRINT("Successful fh_create(%s).", de->filename);
	destroy_path_info(&pi);

	/*b_io_fd fd;
	if ((fd = b_open(fname, flag)), fd < 0) {
		TPRINT("Failed to b_open(%s, %d). Exiting test...", fname, flag);
		TEST_TEARDOWN("TEST_DirUpdate", fd);
		ERR(fd, "Failed to b_open().");
	}*/

	TPRINT("Successful TEST_DirUpdate suite. Exiting test...");
	TEST_TEARDOWN("TEST_DirUpdate", ret);
	return ret;
}

// test removing nested directory & "." and ".."
int TEST_Rmdir(void) {

	int ret;
	TEST_SETUP("TEST_Rmdir", ret);

	fs_mkdir("/testdir", 0);
	fs_mkdir("testdir/nested", 0);

	int result = fs_rmdir("/testdir/nested");
	assert(result == MFS_SUCCESS);
	assert(fs_isDir("/testdir/nested") == 0);
	TPRINT("PASSED: Removing nested directory");

	fs_setcwd("/testdir");
	result = fs_rmdir(".");
	assert(result != MFS_SUCCESS);
	result = fs_rmdir("..");
	assert(result != MFS_SUCCESS);
	TPRINT("PASSED: Cannot remove . or .. directories");

	fs_setcwd("/");
	fs_rmdir("/testdir");

	TEST_TEARDOWN("TEST_Rmdir", ret);
	return ret;
}

int TEST_Delete(void) {
#ifndef INCLUDE_B_IO
	int ret;
	TEST_SETUP("TEST_Delete", ret);

	fs_mkdir("/testdir", 0);

	int fd = b_open("testdir/testfile", O_CREAT);
	assert(fd >= 0);
	b_close(fd);

	// does file exist
	assert(fs_isFile("/testdir/testfile") == 1);
	TPRINT("PASSED: File creation successful");

	int result = fs_delete("/testdir/testfile");
	assert(result == MFS_SUCCESS);

	// file shouldnt exist anymore
	assert(fs_isFile("/testdir/testfile") == 0);
	TPRINT("PASSED: File deletion successful");

	// try to delete directory
	// should fail
	result = fs_delete("/testdir");
	assert(result != MFS_SUCCESS);
	TPRINT("PASSED: Cannot delete directory with fs_delete");

	// try to delete file that doesnt exist
	// should fail

	result = fs_delete("/testdir/nonexistent");
	assert(result != MFS_SUCCESS);
	TPRINT("PASSED: Cannot delete non-existent file");

	fs_rmdir("/testdir");
	TEST_TEARDOWN("TEST_Delete", ret);
	return ret;
#else
	return -1;
#endif
}

int TEST_isDir(void) {
	int ret;
	TEST_SETUP("TEST_isDir", ret);

	assert(fs_isDir("/") == 1);
	TPRINT("PASSED: root is a directory");

	fs_mkdir("/testdir", 0);
	assert(fs_isDir("/testdir") == 1);
	TPRINT("PASSED: Created directory is recognized as directory");

	assert(fs_isDir("/nonexistent") == 0);
	TPRINT("PASSED: Non-existent path is not recognized as directory");

	fs_rmdir("/testdir");

	TEST_TEARDOWN("TEST_IsDir", ret);
	return ret;
}

int TEST_DirExtend(void) {
	int ret;
	TEST_SETUP("TEST_DirExtend: START and initialize filesystem", ret);

	// write our memory first, so we can test traversing from disk
	TEST_TEARDOWN("TEST_DirExtend: EXIT and write filesystem", ret);

	TEST_SETUP("TEST_DirExtend: BEGIN testing with existing filesystem", ret);

	// Expected behavior:
	// 	root starts at ROOT_CLUSTER
	// 	until ROOT_SIZE / DIRENT_PER_CLUSTER
	WORD dirents_per_cluster = DIRENT_PER_CLUSTER(vcb);
	WORD root_cluster = ROOT_CLUSTER(vcb);
	WORD root_end = root_cluster + (ROOT_SIZE(vcb) / dirents_per_cluster);
	WORD root_size = ROOT_SIZE(vcb);

	// before testing, ensure root is how we expect (a test in its own right):
	for (WORD i = root_cluster; i < root_end - 1; i++) {
		assert(fat[i] == i + 1);
	}

	// confirm root terminates correctly - this should change when we extend.
	assert(fat[root_end - 1] == END_OF_FILE);

	// Begin extend test:
	char s[256] = "a";
	int rootdirs = vcb->rootdirs;
	int amt = 10;
	for (int i = 0; i < rootdirs + amt; i++) {
		TPRINT("Directory name: %s", s);
		fs_mkdir(s, 0);
		strcat(s, "a");
	}

	// We should make sure that we choose an amt that is an even multiple of
	// dirents_per_cluster for the purpose of this test.
	assert(amt % dirents_per_cluster == 0);
	WORD grow = amt / dirents_per_cluster;

	// confirm root looks good in the FAT.
	for (WORD i = 0; i < root_size - 1; i++) {
		assert(fat[root_cluster + i] == root_cluster + i + 1);
	}

	// fat[root_cluster] (which previously pointed at END_OF_FILE) should now
	// point to a next valid cluster somewhere on disk.
	assert(fat[root_end - 1] != END_OF_FILE);

	WORD new_root_end = root_end + grow;
	for (WORD i = root_end - 1; i < new_root_end - 1; i++) {
		assert(fat[i] == i + 1);
	}

	assert(fat[new_root_end - 1] == END_OF_FILE);

	// test extending a directory that's not root
	char *s2 = "/a/a";
	for (int i = 0; i < amt; i++) {
		TPRINT("Directory name: %s", s2);
		fs_mkdir(s2, 0);
		strcat(s2, "a");
	}

	fs_setcwd("/a");
	WORD start_cluster = cwd[DOT].start_cluster;

	Context ctx;
	ctx.cluster = start_cluster;
	ctx.data = NULL;
	ctx.clusters = INVALID_WORD;
	int clusters = traverse_fat(NULL, &ctx);

	WORD initial = 1;
	WORD expected = initial + grow;
	assert(clusters == expected);

	TEST_TEARDOWN("TEST_DirExtend", ret);
	return ret;
}

#define OPENDIR_INPROG

int TEST_DirTrim(void) {
	int ret;
	TEST_SETUP("TEST_DirTrim", ret);

	// create trimtest and 5 sub dirs
	assert(fs_mkdir("/trimtest", 0) == MFS_SUCCESS);
	for (int i = 0; i < 5; i++) {
		char path[32];
		snprintf(path, sizeof(path), "/trimtest/sub%d", i);
		assert(fs_mkdir(path, 0) == MFS_SUCCESS);
	}

	// open dir and capture metadata
	fdDir *dir_fd = fs_opendir("/trimtest");
	assert(dir_fd);
	DIRENT *d = dir_fd->directory;

	// recording ald size
	DWORD before_sz = d[DOT].filesize;
	WORD before_recl = d[DOT].reclen;
	printf("Before trim: size=%u, reclen=%u\n", before_sz, before_recl);

	// mark two entries unused  and adjust reclen
	d[5].filename[0] = DIR_UNUSED; // remove sub3
	d[6].filename[0] = DIR_UNUSED; // remove sub4
	d[DOT].reclen -= 2;

	// calling raw
	ret = dir_trim(d, d[DOT]);
	printf(">> dir_trim returned %d (MFS_SUCCESS is %d)\n", ret, MFS_SUCCESS);
	assert(ret == MFS_SUCCESS);
	printf("After  trim: size=%u, reclen=%u\n", d[DOT].filesize, d[DOT].reclen);
	assert(d[DOT].filesize < before_sz);
	assert(d[DOT].reclen == before_recl - 2);

	// raw read back clusters and count live entries
	{
		DWORD new_size = d[DOT].filesize;
		WORD nclust = BYTES_TO_CLUSTERS(vcb, new_size);
		BYTE *buf = calloc(new_size, 1);
		assert(buf);

		// read_data returns number of clusters read
		assert(read_data(d[DOT].start_cluster, buf, nclust) == nclust);

		DIRENT *ents = (DIRENT *)buf;
		int total = new_size / sizeof(DIRENT);
		int cnt = 0;
		for (int i = 0; i < total; i++) {
			if (ents[i].filename[0] == DIR_TERMINATE)
				break;
			if ((uint8_t)ents[i].filename[0] != DIR_UNUSED)
				cnt++;
		}
		free(buf);
		assert(cnt == d[DOT].reclen);
	}

#ifndef OPENDIR_INPROG
	// full API read fs_readdir
	fs_closedir(dir_fd);
	dir_fd = fs_opendir("/trimtest");
	int seen = 0;
	struct fs_diriteminfo *di;
	while ((di = fs_readdir(dir_fd)) != NULL) {
		seen++;
	}
	assert(seen == d[DOT].reclen);
	fs_closedir(dir_fd);
#endif

	assert(fs_rmdir("/trimtest") == MFS_SUCCESS);

	TEST_TEARDOWN("TEST_DirTrim", ret);
	return ret;
}

int TEST_TraverseFat(void) {
	int ret;
	TEST_SETUP("TEST_TraverseFat: START and initialize filesystem", ret);

	// right our memory first, so we can test traversing from disk
	TEST_TEARDOWN("TEST_TraverseFat: EXIT and write filesystem", ret);

	TEST_SETUP(
		"TEST_TraverseFAT: BEGIN testing filesystem integrity and traversal",
		ret);

	// xxx does this cause a problem when cwd is in memory and we try to read
	// from it? we might need to write cwd immediately and manage two states, OR
	// always grab rootfs/cwd from memory on our read routine.

	// assuming initial disk state...
	// our VCB EOF is at cluster 0
	Context ctx;
	ctx.cluster = 0;
	ctx.data = NULL;
	ctx.clusters = INVALID_WORD;
	int count = traverse_fat(NULL, &ctx);
	DPRINT("count: %d", count);
	assert(count == 1);

	// we'd never load a second VCB, but we do here to test:
	// malloc(2) because we want to replace garbage from what we read from disk;
	// if disk doesn't initialize it, that's a failed test-case.
	VCB *vcb_clone = malloc(vcb->bytes_per_sector * sizeof(BYTE));
	if (vcb_clone == NULL) {
		ERR(MFS_FAILURE, "calloc failed");
	}

	ctx.cluster = 0;
	ctx.data = (void *)vcb_clone;
	ctx.clusters = INVALID_WORD;
	count = traverse_fat(read_data_helper, &ctx);
	assert(count == 1);

	DDUMP(vcb, vcb->bytes_per_sector, "vcb");
	DDUMP(vcb_clone, vcb->bytes_per_sector, "vcb_clone");
	DPRINT("vcb->init: %d", vcb->init);
	DPRINT("vcb_clone->init: %d", vcb_clone->init);

	assert(vcb->init == vcb_clone->init);
	for (int i = 0; i < OEM_SIZE; i++) {
		assert(vcb->oem[i] == vcb_clone->oem[i]);
	}
	assert(vcb->bytes_per_sector == vcb_clone->bytes_per_sector);
	assert(vcb->sectors_per_cluster == vcb_clone->sectors_per_cluster);
	assert(vcb->reserved_sectors == vcb_clone->reserved_sectors);
	assert(vcb->fatnum == vcb_clone->fatnum);
	assert(vcb->rootdirs == vcb_clone->rootdirs);
	assert(vcb->sectors_per_fat == vcb_clone->sectors_per_fat);
	assert(vcb->total_clusters == vcb_clone->total_clusters);
	assert(vcb->hidden == vcb_clone->hidden);
	assert(vcb->signature == vcb_clone->signature);
	assert(vcb->id == vcb_clone->id);
	for (int i = 0; i < LABEL_SIZE; i++) {
		assert(vcb->label[i] == vcb_clone->label[i]);
	}
	for (int i = 0; i < SYSID_SIZE; i++) {
		assert(vcb->sysid[i] == vcb_clone->sysid[i]);
	}

	if (vcb_clone != NULL) {
		free(vcb_clone);
	}

	// read in FAT from disk
	uint64_t fat_size_bytes = vcb->sectors_per_fat * vcb->bytes_per_sector;
	uint64_t num_entries = fat_size_bytes / sizeof(FAT);

	FAT *fat_clone = malloc(num_entries * sizeof(FAT));
	if (fat_clone == NULL) {
		ERR(MFS_FAILURE, "malloc failed");
	}

	ctx.cluster = 1; // fat starts immediately after vcb
	ctx.data = (void *)fat_clone;
	ctx.clusters = INVALID_WORD;
	count = traverse_fat(read_data_helper, &ctx);
	assert(count == vcb->sectors_per_fat);

	// make sure vcb is correct in memory fat and read fat
	assert(fat[0] == fat_clone[0]);

	int sectors = vcb->sectors_per_fat;
	DPRINT("sectors: %d", sectors);

	// fat starts at one
	for (int j = 1; j < sectors; j++) {
		DPRINT("FAT cluster key: %d", j);
		DPRINT("FAT clone cluster key: %d", j);
		DPRINT("FAT cluster value: %d", fat[j]);
		DPRINT("FAT clone cluster value: %d", fat_clone[j]);
		assert(fat[j] == fat_clone[j]);
	}

	// fat ends at `sectors + 1`
	assert(fat[sectors + 1] == fat_clone[sectors + 1]);
	DPRINT("FAT cluster key: %d", sectors + 1);
	DPRINT("FAT cluster value: %d", fat[sectors + 1]);
	DPRINT("FAT clone cluster key: %d", sectors + 1);
	DPRINT("FAT cluster value: %d", fat_clone[sectors + 1]);
	DPRINT("FAT cluster end of file: %d", sectors + 1);

	if (fat_clone != NULL) {
		free(fat_clone);
	}

	// recall: we immediately wrote everything in this test case, so rootfs in
	// memory should match on disk
	DPRINT("ROOT_SIZE: %d", (int)ROOT_SIZE(vcb));
	int rootsize =
		(int)ROOT_SIZE(vcb) * vcb->sectors_per_cluster * vcb->bytes_per_sector;
	DPRINT("rootsize: %d", rootsize);
	int rootstart = ROOT_CLUSTER(vcb);
	DPRINT("rootstart: %d", rootstart);

	DIRENT *rootfs_clone = malloc(rootsize * sizeof(BYTE));
	if (rootfs_clone == NULL) {
		ERR(MFS_FAILURE, "malloc failed");
	}

	ctx.cluster = rootstart;
	ctx.data = rootfs_clone;
	ctx.clusters = INVALID_WORD;
	count = traverse_fat(read_data_helper, &ctx);
	assert(count == (int)ROOT_SIZE(vcb));

	DDUMP(rootfs, rootsize, "rootfs");
	DDUMP(rootfs_clone, rootsize, "rootfs_clone");

	// Test rootfs against rootfs_clone:
	// xxx times should match, but if they don't test can be done differently
	int cluster_size = CLUSTER_SIZE(vcb);
	for (int i = 0; i < cluster_size; i++) {
		BYTE orig_byte = ((BYTE *)rootfs)[i];
		BYTE clone_byte = ((BYTE *)rootfs_clone)[i];
		DPRINT("orig_byte: %02x", orig_byte);
		DPRINT("clone_byte: %02x", clone_byte);
		assert(orig_byte == clone_byte);
	}

	// check the next sector and make sure there's no garbage on disk or in
	// memory
	BYTE empty_cluster[cluster_size];
	memset(empty_cluster, 0, cluster_size);
	for (int i = 0; i < cluster_size; i++) {
		BYTE orig_byte = ((BYTE *)rootfs)[cluster_size + i];
		BYTE clone_byte = ((BYTE *)rootfs_clone)[cluster_size + i];
		BYTE cmp_byte = empty_cluster[i];

		// chaining comparison
		assert(orig_byte == clone_byte);
		assert(clone_byte == cmp_byte);
	}

	// write/read our clone rootfs to disk a couple different ways using
	// freespace utilities and confirm correctness.
	ull_t rootsize_ull = (ull_t)rootsize;
	Chunk *chunk = free_alloc(&rootsize_ull, NULL);
	if (chunk == NULL) {
		ERR(MFS_FAILURE, "free_alloc failed");
	}

	DPRINT("rootsize: %d", rootsize);
	DPRINT("chunk->size: %d", chunk->size);
	// there's a case where rootsize is mismatched to Chunk size (if root wasn't
	// an even offset of CLUSTER_SIZE), but we still want to have some sort of
	// test confirming they match. This guards against the edge case, but still
	// checks in the case they should match.
	if (rootsize % cluster_size == 0) {
		assert(rootsize == (int)chunk->size);
	}

	// We always memcpy the buffer's over, since Chunk is preallocated
	memcpy(chunk->buf, rootfs_clone, rootsize);

	// Warning: rootfs_clone's start_cluster due to mkdirent is not going to
	// match! That's OK for this test.
	WORD start_cluster = chunk->clusters[0];

	if ((ret = free_commit(&chunk)), ret != MFS_SUCCESS) {
		return ret;
	}
	TPRINT("PASSED free_commit");

	// clear rootfs_clone to prepare to read back into it
	memset(rootfs_clone, 0, rootsize);

	ctx.cluster = start_cluster;
	ctx.data = (void *)rootfs_clone;
	ctx.clusters = INVALID_WORD;
	count = traverse_fat(read_data_helper, &ctx);
	DPRINT("count: %d", count);
	DPRINT("ROOT_SIZE: %u", ROOT_SIZE(vcb));

	// FIXME: count handling in traverse_fat is incorrect!
	// assert(count == (int)ROOT_SIZE(vcb));

	// Test rootfs against rootfs_clone v2:
	for (int i = 0; i < cluster_size; i++) {
		BYTE orig_byte = ((BYTE *)rootfs)[i];
		BYTE clone_byte = ((BYTE *)rootfs_clone)[i];
		assert(orig_byte == clone_byte);
	}

	// check the next sector and make sure there's no garbage on disk or in
	// memory
	for (int i = 0; i < cluster_size; i++) {
		BYTE orig_byte = ((BYTE *)rootfs)[cluster_size + i];
		BYTE clone_byte = ((BYTE *)rootfs_clone)[cluster_size + i];
		BYTE cmp_byte = empty_cluster[i];

		// chaining comparison
		assert(orig_byte == clone_byte);
		assert(clone_byte == cmp_byte);
	}

	// write just the first sector to some random block and read it again:
	WORD rand_cluster = 500;
	DIRENT *rootfs_cluster = calloc(CLUSTER_SIZE(vcb), sizeof(BYTE));
	if (rootfs_cluster == NULL) {
		ERR(MFS_FAILURE, "calloc failed");
	}
	memcpy(rootfs_cluster, rootfs_clone, CLUSTER_SIZE(vcb));

	ctx.cluster = rand_cluster;
	ctx.data = (void *)rootfs_cluster;
	ctx.clusters = INVALID_WORD;
	if ((ret = write_data_helper(&ctx)), ret != MFS_SUCCESS) {
		return ret;
	}

	// we want malloc(2) here, because we *should* completely instantiate it
	// with correct data from disk. If we don't that's a failed testcase!
	DIRENT *rootfs_cluster_match = malloc(CLUSTER_SIZE(vcb) * sizeof(BYTE));
	if (rootfs_cluster_match == NULL) {
		ERR(MFS_FAILURE, "malloc failed");
	}

	ctx.cluster = rand_cluster;
	ctx.data = (void *)rootfs_cluster_match;
	ctx.clusters = INVALID_WORD;
	if ((ret = read_data_helper(&ctx)), ret != MFS_SUCCESS) {
		return ret;
	}

	// Test everything matches (only first sector here):
	for (int i = 0; i < cluster_size; i++) {
		BYTE orig_byte = ((BYTE *)rootfs)[i];
		BYTE clone_byte = ((BYTE *)rootfs_clone)[i];
		BYTE cluster_byte = ((BYTE *)rootfs_cluster)[i];
		BYTE match_byte = ((BYTE *)rootfs_cluster_match)[i];

		// chaining comparison
		assert(orig_byte == clone_byte);
		assert(clone_byte == cluster_byte);
		assert(cluster_byte == match_byte);
	}

	if (rootfs_clone != NULL) {
		destroy_dirvec(&rootfs_clone);
	}
	if (rootfs_cluster != NULL) {
		destroy_dirvec(&rootfs_cluster);
	}
	if (rootfs_cluster_match != NULL) {
		destroy_dirvec(&rootfs_cluster_match);
	}

	TPRINT("PASSED all tests");

	TEST_TEARDOWN(
		"TEST_TraverseFat: END testing filesystem integrity and traversal",
		ret);

	return ret;
}
//------------------------------------------------------------------------------
// Write one cluster and verify write_data returns 1
int TEST_WriteData(void) {
	int ret;
	TEST_SETUP("TEST_WriteData", ret);

	// allocate one cluster
	TPRINT("TEST_WriteData: START: One cluster");
	ull_t size = CLUSTER_SIZE(vcb);
	Chunk *chunk = free_alloc(&size, NULL);
	assert(chunk && chunk->clusters);

	// fill pattern
	TPRINT("TEST_WriteData: BEGIN: Fill pattern");
	for (DWORD i = 0; i < (DWORD)chunk->size; i++) {
		chunk->buf[i] = (BYTE)MAX_BYTE;
	}
	TPRINT("TEST_WriteData: END: Fill pattern");

	// write the data with low-level API
	TPRINT("TEST_WriteData: BEGIN: Low-level");
	int written = write_data(chunk->clusters[0], chunk->buf, 1);
	assert(written == 1);

	// read the data with low-level API
	memset(chunk->buf, 0, chunk->size);
	int read = read_data(chunk->clusters[0], chunk->buf, 1);
	assert(read == 1);
	TPRINT("TEST_WriteData: END: Low-level");

	// confirm fill pattern
	TPRINT("TEST_WriteData: BEGIN: free_commit");
	for (DWORD i = 0; i < (DWORD)chunk->size; i++) {
		assert(chunk->buf[i] == (BYTE)(MAX_BYTE));
	}

	// do a different fill pattern
	for (DWORD i = 0; i < (DWORD)chunk->size; i++) {
		chunk->buf[i] = (BYTE)(i % 256);
	}

	DWORD size_after = chunk->size;
	WORD start_after = chunk->clusters[0];

	// commit the Chunk (and write it).
	assert(free_commit(&chunk) == MFS_SUCCESS);
	TPRINT("TEST_WriteData: END: free_commit");

	// read back with low-level API:
	BYTE *buf = malloc(size * sizeof(BYTE));
	if (buf == NULL) {
		ERR(MFS_FAILURE, "malloc failed");
	}

	read = read_data(start_after, buf, 1);
	assert(read == 1);
	for (WORD i = 0; i < size_after; i++) {
		assert(buf[i] == (BYTE)(i % 256));
	}

	TPRINT("TEST_WriteData: PASSED: One cluster");

	// try a large size: 2M
	TPRINT("TEST_WriteData: START: Large data");
	ull_t large = pow(2, 20) * 2;
	WORD clusters = BYTES_TO_CLUSTERS(vcb, large);

	Chunk *chunk2 = free_alloc(&large, NULL);
	assert(chunk2 && chunk2->clusters);
	assert(chunk2->size == clusters * CLUSTER_SIZE(vcb));

	DWORD size2 = chunk2->size;
	WORD start2 = chunk2->clusters[0];

	// fill pattern
	for (DWORD i = 0; i < chunk2->size; i++) {
		chunk2->buf[i] = (BYTE)(i % 256);
	}

	assert(free_commit(&chunk2) == MFS_SUCCESS);

	// read it back
	BYTE *buf2 = malloc(size2 * sizeof(BYTE));
	if (buf2 == NULL) {
		ERR(MFS_FAILURE, "malloc failed");
	}
	read = read_data(start2, buf2, INVALID_WORD);

	for (DWORD i = 0; i < size; i++) {
		assert(buf2[i] == (BYTE)(i % 256));
	}

	TPRINT("TEST_WriteData: END: Large data");

	// cleanup:
	free(buf);
	free(buf2);

	TEST_TEARDOWN("TEST_WriteData", ret);
	return ret;
}

// read back what we just wrote and verify contents
int TEST_ReadData(void) {
	int ret;
	TEST_SETUP("TEST_ReadData", ret);

	// allocate & write
	ull_t size = CLUSTER_SIZE(vcb);
	Chunk *chunk = free_alloc(&size, NULL);
	assert(chunk && chunk->clusters);
	for (WORD i = 0; i < (WORD)chunk->size; i++) {
		chunk->buf[i] = (BYTE)((i * 3) & 0xFF);
	}
	assert(write_data(chunk->clusters[0], chunk->buf, 1) == 1);

	// read into separate buffer
	BYTE *readbuf = malloc(size);
	assert(readbuf);
	int readcnt = read_data(chunk->clusters[0], readbuf, 1);
	assert(readcnt == 1);
	for (WORD i = 0; i < (WORD)size; i++) {
		assert(readbuf[i] == chunk->buf[i]);
	}
	free(readbuf);

	assert(free_commit(&chunk) == MFS_SUCCESS);

	TEST_TEARDOWN("TEST_ReadData", ret);
	return ret;
}

// free_grow should return NULL when no growth is needed
int TEST_FreeGrow(void) {
	int ret;
	TEST_SETUP("TEST_FreeGrow", ret);

	// allocate a weird offset of size
	ull_t size1 = 10000; // 10 kb (NOT 10 kib)
	Chunk *chunk1 = free_alloc(&size1, NULL);
	assert(chunk1 && chunk1->clusters);

	DWORD roundup1 = BYTES_TO_CLUSTER_BYTES(vcb, size1);
	assert(chunk1->size == roundup1);

	WORD clusters1 = roundup1 / CLUSTER_SIZE(vcb);
	WORD start1 = chunk1->clusters[0];
	for (WORD i = 0; i < clusters1; i++) {
		WORD clus = chunk1->clusters[i];
		assert(fat[clus] == (WORD)RESERVED_CLUSTER);
	}

	// grab last index of disk allocation for later confirmation of grow
	WORD last1 = chunk1->clusters[clusters1 - 1];
	DPRINT("fat[last1: %d]: %d", last1, fat[last1]);

	memset(chunk1->buf, (BYTE)'a', size1);
	assert(free_commit(&chunk1) == MFS_SUCCESS);

	// read back disk
	BYTE buf1[roundup1];
	ret = read_data(start1, buf1, INVALID_WORD);

	for (DWORD i = 0; i < size1; i++) {
		assert(buf1[i] == (BYTE)'a');
	}
	for (DWORD i = size1; i < roundup1; i++) {
		assert(buf1[i] == (BYTE)0);
	}

	// requesting the same exact size -> no growth
	Chunk *grow11 = free_grow(start1, size1);
	assert(grow11 == NULL);

	// requesting the same exact size, but rounded up to cluster -> no growth
	Chunk *grow12 = free_grow(start1, roundup1);
	assert(grow12 == NULL);

	// START: actually grow: confirm state
	// confirm last index points to EOF in fat
	assert(fat[last1] == END_OF_FILE);
	DPRINT("fat[last1: %d]: %d", last1, fat[last1]);

	ull_t growsize1 = 100000; // 100 kb (NOT 100 kib)
	Chunk *grow13 = free_grow(start1, growsize1);

	// confirm last index no longer points to EOF in fat
	assert(fat[last1] < FREE_CLUSTER);

	DWORD growdiff1 = growsize1 - roundup1;
	DWORD grow_roundup1 = BYTES_TO_CLUSTER_BYTES(vcb, growdiff1);
	WORD grow_clusters1 = grow_roundup1 / CLUSTER_SIZE(vcb);

	DPRINT("roundup1=%d, clusters1=%d, growdiff1=%d, grow_roundup1=%d, "
		   "grow_clusters1=%d",
		   roundup1, clusters1, growdiff1, grow_roundup1, grow_clusters1);

	for (WORD i = 0; i < grow_clusters1; i++) {
		WORD clus = grow13->clusters[i];
		assert(fat[clus] == (WORD)RESERVED_CLUSTER);
	}

	// grab last index of disk allocation after grow, to confirm fat next is EOF
	WORD growlast1 = grow13->clusters[grow_clusters1 - 1];

	DPRINT("size1=%llu, growsize1=%llu, roundup1=%u, grow_roundup1=%u, "
		   "grow13->size=%u",
		   size1, growsize1, roundup1, grow_roundup1, grow13->size);
	assert(grow13->size == grow_clusters1 * CLUSTER_SIZE(vcb));

	// write some bytes to the grow buffer
	memset(grow13->buf, (BYTE)'b', grow_roundup1);

	assert(free_commit(&grow13) == MFS_SUCCESS);

	DPRINT("fat[growlast1]=%d, growlast1=%d", fat[growlast1], growlast1);
	assert(fat[growlast1] == END_OF_FILE);

	// read back the entire chain
	BYTE growbuf1[grow_roundup1 + roundup1];
	ret = read_data(start1, growbuf1, INVALID_WORD);

	// confirm correctly written on disk:
	for (DWORD i = 0; i < size1; i++) {
		assert(growbuf1[i] == (BYTE)'a');
	}
	for (DWORD i = size1; i < roundup1; i++) {
		assert(growbuf1[i] == (BYTE)0);
	}
	for (DWORD i = roundup1; i < growsize1; i++) {
		assert(growbuf1[i] == (BYTE)'b');
	}
	for (DWORD i = growsize1; i < grow_roundup1; i++) {
		assert(growbuf1[i] == (BYTE)0);
	}

	TEST_TEARDOWN("TEST_FreeGrow", ret);
	return ret;
}

// free_shrink should succeed (but not actually free) when shrinking to ≤
// current size
int TEST_FreeShrink(void) {
	int ret;
	TEST_SETUP("TEST_FreeShrink", ret);

	// allocate one cluster
	ull_t size = CLUSTER_SIZE(vcb);
	Chunk *chunk = free_alloc(&size, NULL);
	assert(chunk && chunk->clusters);

	// shrinking to same size → success
	int shrunk = free_shrink(chunk->clusters[0], CLUSTER_SIZE(vcb));
	assert(shrunk == MFS_SUCCESS);

	assert(free_commit(&chunk) == MFS_SUCCESS);

	TEST_TEARDOWN("TEST_FreeShrink", ret);
	return ret;
}

// pack/unpack a known date & time and verify bit-fields
int TEST_TimeConversion(void) {
	int ret;
	TEST_SETUP("TEST_TimeConversion", ret);

	struct tm tm = {0};
	tm.tm_hour = 12;
	tm.tm_min = 34;
	tm.tm_sec = 56;
	tm.tm_year = 2025 - 1900; // year since 1900
	tm.tm_mon = 3;			  // April (0=Jan)
	tm.tm_mday = 15;

	WORD ft = time_to_fat_time(&tm);
	assert(((ft >> 11) & 0x1F) == 12);
	assert(((ft >> 5) & 0x3F) == 34);
	assert((ft & 0x1F) == (56 / 2));

	WORD fd = date_to_fat_date(&tm);
	assert(((fd >> 9) & 0x7F) == (2025 - 1980));
	assert(((fd >> 5) & 0x0F) == (3 + 1));
	assert((fd & 0x1F) == 15);

	TEST_TEARDOWN("TEST_TimeConversion", ret);
	return ret;
}
//------------------------------------------------------------------------------

int try_b_io_init(void) {
	b_init();

	TPRINT("startup was: %d.", startup);

	if (startup != ON) {
		TPRINT("startup was: %d.", startup);
		ERR(MFS_FAILURE, "Failed to b_init.");
	}

	TPRINT("Successful b_io startup.");

	return MFS_SUCCESS;
}

int try_b_io_exit(void) {
	b_exit();

	if (startup != OFF) {
		ERR(MFS_FAILURE, "System did not exit gracefully.");
	}

	TPRINT("Successful b_io shutdown.");
	return MFS_SUCCESS;
}

b_io_fd try_b_io_open(char *filename, int flags, b_io_fd fd) {
	if ((fd = b_open(filename, flags)), fd < 0) {
		ERR(MFS_FAILURE, "Failed to b_open(). Test exiting...");
	}

	TPRINT("Successful b_open(%s). fd is %d. Function exiting...", filename,
		   fd);
	return fd;
}

int try_b_io_close(b_io_fd fd) {
	int ret;
	if ((ret = b_close(fd)), ret != MFS_SUCCESS) {
		ERR(MFS_FAILURE, "Failed to b_close(). Test exiting...");
	}

	TPRINT("Successful b_close(%d). Function exiting...", fd);
	return MFS_SUCCESS;
}

int try_b_io_read(b_io_fd fd, char *buf, int count) {
	int bytes;
	if ((bytes = b_read(fd, buf, count)), bytes < 0) {
		ERR(bytes, "Failed to b_read(). Test exiting...");
	}

	TPRINT("Successfully executed b_read(). Function exiting...");
	return bytes;
}

int try_b_io_write(b_io_fd fd, char *buf, int count) {
	int bytes;
	if ((bytes = b_write(fd, buf, count)), bytes < 0) {
		ERR(bytes, "Failed to b_read(). Test exiting...");
	}

	TPRINT("Successfully executed b_read(). Function exiting...");
	return bytes;
}

int TEST_B_io(void) {
	/* START STAGE 1: SIMPLE INIT/OPEN/READ/WRITE/CLOSE/EXIT */
	int ret;
	TEST_SETUP("TEST_B_io: START: Stage 1", ret);

	// confirm dirent is expected size
	TPRINT("size of DIRENT: %zu", sizeof(DIRENT));
	assert(sizeof(DIRENT) == 256);

	// grab cluster_size as a variable, so we don't keep calculating our macro
	int cluster_size = CLUSTER_SIZE(vcb);

	// make a "pre" dump of the FAT's state before we perform operations
	// DDUMP(fat, (vcb->sectors_per_fat * vcb->bytes_per_sector / sizeof(WORD)),
	//	  "fat pre");

	// test mkdir before file
	TPRINT("TEST_B_io: START fs_mkdir");
	// make a directory for testing b_io functions
	char *dir = "/test";
	if ((ret = fs_mkdir(dir, 0)), ret != MFS_SUCCESS) {
		TPRINT("Failed to mkdir \"%s\". Exiting test...", dir);
	}
	TPRINT("TEST_B_io: PASSED fs_mkdir");

	// make a "post" dump of that FAT's state after mkdir
	// DDUMP(fat, (vcb->sectors_per_fat * vcb->bytes_per_sector) / sizeof(WORD),
	//	  "fat post");

	// make sure there's no reserved clusters that didn't get cleared or marked
	// as unused
	DRESERVED(vcb, fat);

	// try initializing b_io
	if ((ret = try_b_io_init()), ret != MFS_SUCCESS) {
		TPRINT("Failed to b_init() on directory \"%s\". Exiting test...", dir);
		TEST_TEARDOWN("TEST_B_io", ret);
		ERR(ret, "Failed to b_init().");
	}

	// try opening a directory (should fail)
	char *fpath = "/test";
	char *fname = "test";
	int len = strlen(fname);

	int flag = O_RDWR;
	DFLAGS(flag);

	b_io_fd fd = INVALID_FD;

	TPRINT("Trying to open \"%s\".", fname);

	if ((fd = try_b_io_open(fpath, flag, fd)), fd >= 0) {
		TPRINT("Incorrectly opened a directory: \"%s\". Exiting test...",
			   fpath);
		TEST_TEARDOWN("TEST_B_io", ret);
		ERR(ret, "Failed to b_open().");
	}

	TPRINT("Successfully error'd opening dir: \"%s\". Corresponding fd: %d.",
		   fpath, fd);
	// successfully passed expected fail when opening a directory

	// next, try making a file outside of our normal API, to check against our
	// API and make sure our API makes files as we expect

	// NOTE: We should be able to fh_touch with a hand generated file like this,
	// or by using PARSE_PATH_CHECK to generate path_info. The only issue
	// is that if you hand generate it like this, it does not append it to
	// any directory; so, we'll have to append it to a directory too. This will
	// test the entire back mechanisms of our API. When we perform through our
	// API, we should see similar behavior as we've done here.
	fpath = "/my_file";
	fname = "my_file";
	len = strlen(fname);

	BYTE attr = 0;
	mode_t mode = 0x81a4; // stat -c %f myfh: 81a4: 644
	uid_t uid = 0;		  // root
	uid_t gid = 0;		  // root
	ull_t size = 100;

	DIRENT *my_file = calloc(1, sizeof(DIRENT));
	if (my_file == NULL) {
		ERR(MFS_FAILURE, "calloc failed");
	}

	strncpy((char *)my_file->filename, fname, len);
	my_file->start_cluster = INVALID_WORD;
	my_file->attr = attr;
	my_file->reclen = INVALID_WORD;
	my_file->mode = mode;
	my_file->gid = gid;
	my_file->uid = uid;
	my_file->filesize = 0;
	my_file->flags = 0;

	time_t t = time(NULL);
	struct tm *tm_time = localtime(&t);
	if (tm_time == NULL) {
		ERR(MFS_FAILURE, "localtime failed.");
	}

	my_file->ctime = time_to_fat_time(tm_time);
	my_file->cdate = date_to_fat_date(tm_time);
	my_file->atime = time_to_fat_time(tm_time);
	my_file->adate = date_to_fat_date(tm_time);
	my_file->wtime = time_to_fat_time(tm_time);
	my_file->wdate = date_to_fat_date(tm_time);

	TPRINT("Trying to create \"%s\".", fname);

	if ((ret = fh_create(my_file, size)), ret != MFS_SUCCESS) {
		TPRINT("Failed to create file \"%s\". Exiting test...", fname);
		TEST_TEARDOWN("TEST_B_io", ret);
		ERR(ret, "Failed to fh_create().");
	}

	int valid;
	ret = dir_append(&rootfs, *my_file, "my_file", &valid);
	DPRINT("dir_append index: %d", ret);
	assert(ret == 3); // dot, dot dot, test, and my_file

	TPRINT("Successfuly created \"%s\".", fname);

	TPRINT("Trying to open \"%s\".", fname);

	fd = INVALID_FD; // reset fd
	if ((fd = try_b_io_open(fpath, flag, fd)), fd < 0) {
		TPRINT("Could not open file: \"%s\". Exiting test...", fname);
		TEST_TEARDOWN("TEST_B_io", fd);
		ERR(fd, "Failed to b_open().");
	}

	// try closing the file
	if ((ret = try_b_io_close(fd)), ret != MFS_SUCCESS) {
		ERR(ret, "Failed to b_close(). Exiting test...");
	}

	TPRINT("Successfuly created \"%s\" without fh_touch.", fname);
	// we've now created a file without our API to simulate our API.

	// Now let's actually do it the proper way our API does it:
	TPRINT("Trying to create \"%s\" with fh_touch...", fname);

	fpath = "/my_file2";
	fname = "my_file2";
	len = strlen(fname);
	fd = INVALID_FD; // reset fd

	PathInfo *path_info;
	PARSE_PATH_CHECK(fpath, path_info, MFS_FAILURE);

	if (path_info->last_element == NULL) {
		TPRINT("File already exists. Exiting test...");
		destroy_path_info(&path_info);
		TEST_TEARDOWN("TEST_B_io", fd);
		INFO(MFS_FAILURE, "File already exists.");
	}

	if (path_info->index != MFS_NOT_FOUND) {
		TPRINT("File already exists. Exiting test...");
		destroy_path_info(&path_info);
		TEST_TEARDOWN("TEST_B_io", fd);
		INFO(fd, "File already exists.");
	}

	int idx;
	if ((idx = fh_touch(path_info)), idx < 0) {
		destroy_path_info(&path_info);
		TPRINT("Failed to fh_touch(%s). Exiting test...", fname);
		TEST_TEARDOWN("TEST_B_io", idx);
		ERR(idx, "Failed to fh_touch().");
	}

	// The newly created file should either be at idx or `reclen - 1`
	assert(idx == path_info->parent_dir->reclen - 1);
	destroy_path_info(&path_info);

	TPRINT("Testing fh_path_info.");

	PathInfo *pi = fh_path_info(fpath, flag);
	DIRENT *de = &pi->parent_dir[pi->index];

	DPRINT("de->filename: %s", de->filename);
	DPRINT("fname: %s", fname);
	DPRINT("len: %d", len);

	assert(strncmp((char *)de->filename, fname, len) == 0);

	// xxx we might not reset flags in the DE at all, and instead let b_io have
	// complete control over flags
	// assert(de->flags == flag);

	if ((ret = fh_create(de, size)), ret != MFS_SUCCESS) {
		TPRINT("Failed to fh_create(%s). Exiting test...", de->filename);
		destroy_path_info(&path_info);
		TEST_TEARDOWN("TEST_B_io", ret);
		ERR(ret, "Failed to fh_touch().");
	}

	// save the start, because we're about to write data with the low-level API
	WORD start_stage1 = de->start_cluster;

	destroy_path_info(&pi);
	TPRINT("Successful fh_create(%s).", de->filename);
	// we've finished creating the file

	// let's write some data to that file with our low-level API (under our
	// high-level). We'll also read it back and confirm it was written correctly
	// before moving onto our b_io API.
	BYTE stage1buf[cluster_size];

	ret = read_data(start_stage1, stage1buf, 1);
	assert(ret == 1);

	DDUMP(stage1buf, cluster_size, "initial stage1buf on disk");

	for (ull_t i = 0; i < size; i++) {
		stage1buf[i] = (BYTE)'b';
	}

	DDUMP(stage1buf, cluster_size, "stage1buf before write_data");

	ret = write_data(start_stage1, stage1buf, 1);
	assert(ret == 1);

	memset(stage1buf, 0, size);
	ret = read_data(start_stage1, stage1buf, 1);
	assert(ret == 1);

	DDUMP(stage1buf, cluster_size, "stage1buf after read_data");

	for (ull_t i = 0; i < size; i++) {
		assert(stage1buf[i] == (BYTE)'b');
	}

	// Now let's try our b_io API:
	if ((fd = try_b_io_open(fpath, flag, fd)), fd < 0) {
		TPRINT("Could not open file: \"%s\". Exiting test...", fname);
		TEST_TEARDOWN("TEST_B_io", fd);
		ERR(fd, "Failed to b_open().");
	}

	// initialize our buffer for this test
	char *buf = malloc(size * sizeof(char));
	if (buf == NULL) {
		ERR(MFS_FAILURE, "malloc failed");
	}

	// initial read should report nothing
	if ((ret = try_b_io_read(fd, buf, size)), ret < 0) {
		TPRINT("SYSTEM FAILURE\nVariables were:\n"
			   "fd: %d\nbuf: %s\nsize: %llu.",
			   fd, buf, size);
		ERR(MFS_FAILURE, "Failed to b_read(). System exiting...");
	}
	DPRINT("fd: %d", fd);
	DDUMP(fcbArray[fd].buf, CLUSTER_SIZE(vcb), "fcbArray[fd].buf");

	for (ull_t i = 0; i < size; i++) {
		assert(buf[i] == 'b');
	}

	// try writing to the file:
	for (ull_t i = 0; i < size; i++) {
		buf[i] = 'a';
	}

	if ((ret = try_b_io_write(fd, buf, size)), ret < 0) {
		TPRINT("SYSTEM FAILURE\nVariables were:\n"
			   "fd: %d\nbuf: %s\nsizse: %llu.",
			   fd, buf, size);
		ERR(MFS_FAILURE, "Failed to b_write(). System exiting...");
	}
	DPRINT("fd: %d", fd);
	DDUMP(fcbArray[fd].buf, CLUSTER_SIZE(vcb), "fcbArray[fd].buf");

	// try closing the file and commit these changes
	if ((ret = try_b_io_close(fd)), ret != MFS_SUCCESS) {
		ERR(ret, "Failed to b_close(). Exiting test...");
	}

	//  try opening again
	if ((fd = try_b_io_open(fpath, flag, fd)), fd < 0) {
		TPRINT("Could not open file: \"%s\". Exiting test...", fname);
		TEST_TEARDOWN("TEST_B_io", fd);
		ERR(fd, "Failed to b_open().");
	}
	DPRINT("fd: %d", fd);
	DDUMP(fcbArray[fd].buf, CLUSTER_SIZE(vcb), "fcbArray[fd].buf");

	// try reading the file - we should get the bytes we wrote back
	memset(buf, 0, size); // reset our buffer

	DPRINT("buf (BEFORE): %p", buf);
	if ((ret = try_b_io_read(fd, buf, size)), ret < 0) {
		TPRINT("SYSTEM FAILURE\nVariables were:\n"
			   "fd: %d\nbuf: %s\nsize: %llu.",
			   fd, buf, size);
		ERR(MFS_FAILURE, "Failed to b_read(). System exiting...");
	}
	DPRINT("fd: %d", fd);
	DPRINT("buf (AFTER): %p", buf);

	// XXX segfault here? Why? We should have valid state
	// DDUMP(buf, size, "read buf (AFTER)");

	for (ull_t i = 0; i < size; i++) {
		assert(buf[i] == 'b');
	}

	// try reading again with the next increment
	memset(buf, 0, size);
	ret = -1;
	DPRINT("ret (BEFORE): %d", ret);
	if ((ret = try_b_io_read(fd, buf, size)), ret < 0) {
		TPRINT("SYSTEM FAILURE\nVariables were:\n"
			   "fd: %d\nbuf: %s\nsize: %llu.",
			   fd, buf, size);
		ERR(MFS_FAILURE, "Failed to b_read(). System exiting...");
	}
	DPRINT("ret (AFTER) %d", ret);
	// DDUMP(buf, size, "read buf (AFTER)");

	for (ull_t i = 0; i < size; i++) {
		DPRINT("buf[%llu]: %c", i, buf[i]);
		assert(buf[i] == 'a');
	}

	TPRINT("Trying to close %d.", fd);

	// try closing the file
	if ((ret = try_b_io_close(fd)), ret != MFS_SUCCESS) {
		ERR(ret, "Failed to b_close(). Exiting test...");
	}

	// try exiting b_io
	if ((ret = try_b_io_exit()), ret != MFS_SUCCESS) {
		TEST_TEARDOWN("TEST_B_io", ret);
		ERR(ret, "Failed to b_exit(). Exiting test...");
	}

	TEST_TEARDOWN("TEST_B_io: Writing stage 1 to disk", ret); // write to disk
	/* PASSED STAGE 1: SIMPLE INIT/OPEN/READ/WRITE/CLOSE/EXIT */

	/* START STAGE 2: NESTED INIT/OPEN/READ/WRITE/CLOSE/EXIT */
	TEST_SETUP("TEST_B_io: Begin stage 2", ret);
	assert(rootfs != NULL);
	assert(cwd != NULL);

	char cwdstrbuf[FILENAME_SIZE];
	char *cwdstrtest = fs_getcwd(cwdstrbuf, FILENAME_SIZE);
	DPRINT("cwdstrbuf: %s", cwdstrbuf);
	DPRINT("cwdstrtest: %s", cwdstrtest);

	// Let's make it nested for extra complexity:
	fs_mkdir("/foo", 0);
	// cwdstrbuf[FILENAME_SIZE];
	cwdstrtest = fs_getcwd(cwdstrbuf, FILENAME_SIZE);
	DPRINT("cwdstrbuf: %s", cwdstrbuf);
	DPRINT("cwdstrtest: %s", cwdstrtest);

	fs_mkdir("/foo/bar", 0);
	cwdstrtest = fs_getcwd(cwdstrbuf, FILENAME_SIZE);
	DPRINT("cwdstrtest: %s", cwdstrtest);

	// And test relative paths for creation:
	TPRINT("TEST_B_io: START: fs_setcwd");
	fs_setcwd("/foo/bar");
	TPRINT("TEST_B_io: PASSED: fs_setcwd");
	cwdstrtest = fs_getcwd(cwdstrbuf, FILENAME_SIZE);
	DPRINT("cwdstrtest: %s", cwdstrtest);

	char *fname2 = "myfile2";
	b_io_fd fd2 = INVALID_FD;

	/* START: Try to open a non-existent file without O_CREAT */
	// Open without create should fail:
	TPRINT("START: open without O_CREAT");

	fd2 = try_b_io_open(fname2, 0, fd2);
	assert(fd2 == INVALID_FD);

	TPRINT("PASSED: open without O_CREAT");
	/* PASSED: Try to open a non-existent file without O_CREAT */

	/* START: Try a read with O_CREAT (filesize 0) */
	// Open with create should touch:
	TPRINT("START: open with O_CREAT");

	fd2 = try_b_io_open(fname2, O_CREAT, fd2);
	DPRINT("INVALID_FD: %d", INVALID_FD);
	DPRINT("fd2: %d", fd2);
	assert(fd2 >= 0);

	TPRINT("PASSED: open with O_CREAT");

	int count2 = 0xfffff + 1; // try a large file
	char *buf2 = malloc(count2 * sizeof(char));

	if ((ret = try_b_io_read(fd2, buf2, count2)), ret < 0) {
		TPRINT("SYSTEM FAILURE\nVariables were:\n"
			   "fd: %d\nbuf: %s\ncount: %d.",
			   fd2, buf2, count2);
		ERR(MFS_FAILURE, "Failed to b_read(). System exiting...");
	}

	// Should be zero bytes read
	assert(ret == 0);

	// Let's manually inspect the fcbArray:
	assert(fcbArray[fd2].buf != NULL);
	assert(fcbArray[fd2].index == 0);
	assert(fcbArray[fd2].buflen == CLUSTER_SIZE(vcb));

	DIRENT fh2 = fcbArray[fd2].fh;
	int len2 = strlen(fname2);

	DPRINT("fh2.filename: %s", (char *)fh2.filename);
	DPRINT("fh2.start_cluster: %d", fh2.start_cluster);
	DPRINT("fh2.filesize: %d", fh2.filesize);

	assert(strncmp((char *)fh2.filename, fname2, len2) == 0);
	assert(fh2.start_cluster == INVALID_WORD);
	assert(fh2.filesize == 0);
	assert(fcbArray[fd2].loc == 0);
	DFLAGS(fh2.flags);
	assert(fh2.flags == O_CREAT);
	/* PASSED: Try a read with O_CREAT (filesize 0) */

	/* START: Try writing an image to our file */
	// read the image as bytes with libc file functions:
	const char *path = "amd-minimal-wallpaper.png";
	FILE *fh = fopen(path, "rb");
	if (fh == NULL) {
		TEST_TEARDOWN("TEST_B_io", MFS_FAILURE);
		ERR(MFS_FAILURE, "Failed to open image");
	}

	// seek to end to get size
	fseek(fh, 0, SEEK_END);
	DWORD fsize = ftell(fh);
	rewind(fh);

	BYTE *imgbuf = malloc(fsize * sizeof(BYTE));
	if (imgbuf == NULL) {
		fclose(fh);
		TEST_TEARDOWN("TEST_B_io", MFS_FAILURE);
		ERR(MFS_FAILURE, "malloc failed");
	}

	// read image bytes into our image buffer
	int bytes = fread(imgbuf, 1, fsize, fh);
	if ((DWORD)bytes != fsize) {
		free(imgbuf);
		fclose(fh);
		TEST_TEARDOWN("TEST_B_io", MFS_FAILURE);
		ERR(MFS_FAILURE, "fread failed");
	}

	if ((ret = try_b_io_write(fd2, (char *)imgbuf, fsize)), ret < 0) {
		free(imgbuf);
		fclose(fh);
		TPRINT("SYSTEM FAILURE\nVariables were:\n"
			   "fd2: %d\nbuf: %s\nfsize: %d.",
			   fd2, buf, fsize);
		ERR(MFS_FAILURE, "Failed to b_write(). System exiting...");
	}

	// try closing the file
	if ((ret = try_b_io_close(fd2)), ret != MFS_SUCCESS) {
		ERR(ret, "Failed to b_close(). Exiting test...");
	}
	/* PASSED: Try writing an image to our file */

	/* START: Try reading back image we wrote */
	fd2 = INVALID_FD; // reset fd

	fd2 = try_b_io_open(fname2, O_CREAT, fd2);
	DPRINT("INVALID_FD: %d", INVALID_FD);
	DPRINT("fd2: %d", fd2);
	assert(fd2 >= 0);

	// read the entire image back and compare with original
	BYTE *testbuf = malloc(fsize * sizeof(BYTE));
	if (testbuf == NULL) {
		free(imgbuf);
		fclose(fh);
		TEST_TEARDOWN("TEST_B_io", MFS_FAILURE);
		ERR(MFS_FAILURE, "malloc failed");
	}

	if ((ret = try_b_io_read(fd2, (char *)testbuf, fsize)), ret < 0) {
		free(imgbuf);
		free(testbuf);
		fclose(fh);
		TPRINT("SYSTEM FAILURE\nVariables were:\n"
			   "fd2: %d\nbuf: %s\nfsize: %d.",
			   fd2, buf, fsize);
		ERR(MFS_FAILURE, "Failed to b_write(). System exiting...");
	}

	DDUMP(imgbuf, CLUSTER_SIZE(vcb), "imgbuf stage 1");
	DDUMP(testbuf, CLUSTER_SIZE(vcb), "testbuf stage 1");
	DDUMP(imgbuf + CLUSTER_SIZE(vcb), CLUSTER_SIZE(vcb), "imgbuf stage 2");
	DDUMP(testbuf + CLUSTER_SIZE(vcb), CLUSTER_SIZE(vcb), "testbuf stage 2");

	for (DWORD i = 0; i < fsize; i++) {
		DPRINT("imgbuf[%d] byte: 0x%02x", i, imgbuf[i]);
		DPRINT("testbuf[%d] byte: 0x%02x", i, testbuf[i]);
		assert(imgbuf[i] == testbuf[i]);
	}
	/* PASSED: Try reading back image we wrote */

	// Begin stage 3: Confirm our disk state matches what we expect.
	TEST_TEARDOWN("TEST_B_io: Writing stage 2 to disk", ret); // write to disk
	TEST_SETUP("TEST_B_io: Begin stage 3", ret);

	// try absolute path now:
	char *fname3 = "/foo/bar/myfile2";
	b_io_fd fd3 = INVALID_FD;

	// Open with create should touch:
	TPRINT("START: open with O_CREAT");

	if ((fd3 = try_b_io_open(fname3, O_CREAT, fd3)), fd3 < 0) {
		TPRINT("FAILED: open with O_CREAT: %s", fname3);
		TEST_TEARDOWN("TEST_B_io", fd3);
		ERR(fd3, "Open expected to succeed");
	}

	TPRINT("PASSED: open with O_CREAT");

	// Let's test our internal buffer:
	int multiplier = 3;
	int offset = 5;
	int edgesize = (CLUSTER_SIZE(vcb) * multiplier) + offset;
	BYTE *edgebuf = malloc(edgesize * sizeof(BYTE));
	if (edgebuf == NULL) {
		// XXX cleanup
		return -1;
	}

	if ((ret = try_b_io_read(fd3, (char *)edgebuf, edgesize)), ret < 0) {
		TPRINT("SYSTEM FAILURE\nVariables were:\n"
			   "fd3: %d\nbuf: %s\nedgesize: %d.",
			   fd3, edgebuf, edgesize);
		ERR(MFS_FAILURE, "Failed to b_read(). System exiting...");
	}

	// Should match edgesize
	assert(ret == edgesize);

	// Let's manually inspect the fcbArray:
	assert(fcbArray[fd3].buf != NULL);
	DPRINT("fcbArray[%d].index: %d", fd3, fcbArray[fd3].index);
	assert(fcbArray[fd3].index == offset);
	assert(fcbArray[fd3].buflen == CLUSTER_SIZE(vcb));

	DIRENT fh3 = fcbArray[fd3].fh;
	int len3 = strlen(fname3);
	DPRINT("TEST: fname3 \"%s\" length = %d", fname3, len3);

	DPRINT("fname3: %s", (char *)fname3);
	DPRINT("len3: %d", len);
	DPRINT("fh3.filename: %s", (char *)fh3.filename);

	assert(strstr(fname3, (char *)fh3.filename) != NULL);
	assert(fh3.filesize == fsize);
	assert(fcbArray[fd3].loc == multiplier);
	assert(fh3.start_cluster != INVALID_WORD);
	assert(fh3.filesize == fsize);

	char *fcbbuf = fcbArray[fd3].buf;
	int idx3 = 0;

	while (idx3 < cluster_size * multiplier) {
		assert(edgebuf[idx3] == imgbuf[idx3]);
		idx3++;
	}
	DPRINT("idx3: %d", idx3);
	DPRINT("fcbArray[%d].index: %d", fd3, fcbArray[fd3].index);

	// for calculating how many clusters we're offset before fcbbuf's index
	int cluster_offset = (cluster_size * multiplier);

	// check imgbuf, fcbbuf, and edgebuf
	while (idx3 < edgesize) {
		assert(edgebuf[idx3] == imgbuf[idx3]);
		assert(fcbbuf[idx3 - cluster_offset] == edgebuf[idx3]);
		idx3++;
	}
	DPRINT("idx3: %d", idx3);
	DPRINT("fcbArray[%d].index: %d", fd3, fcbArray[fd3].index);

	// ensure idx3 matches index at this point
	assert(idx3 - cluster_offset == fcbArray[fd3].index);

	// ensure the rest of fcbbuf matches
	int rem = CLUSTER_SIZE(vcb) * (multiplier + 1);
	while (idx3 < rem) {
		assert(fcbbuf[idx3 - cluster_offset] == imgbuf[idx3]);
		idx3++;
	}

	// write a couple dirty bytes
	int dirtystart = fcbArray[fd3].index;
	BYTE dirtybytes[offset];
	for (int i = 0; i < offset; i++) {
		dirtybytes[i] = (BYTE)MAX_BYTE;
	}

	DDUMP(dirtybytes, offset, "dirtybytes");

	if ((ret = try_b_io_write(fd3, (char *)dirtybytes, offset)), ret < 0) {
		TPRINT("SYSTEM FAILURE\nVariables were:\n"
			   "fd3: %d\ndirtybytes: %s\noffset: %d.",
			   fd3, dirtybytes, offset);
		ERR(MFS_FAILURE, "Failed to b_write(). System exiting...");
	}

	// confirm fcbbuf is correct
	int newidx = fcbArray[fd3].index;
	assert(newidx == dirtystart + offset);
	for (int i = dirtystart; i < newidx; i++) {
		DPRINT("fcbbuf[%d]: 0x%02x", i, (BYTE)fcbbuf[i]);
		assert((BYTE)fcbbuf[i] == (BYTE)MAX_BYTE);
	}

	// confirm rest of fcbbuf still matches imgbuf
	for (int i = newidx; i < cluster_size; i++) {
		int imgbufidx = newidx + (cluster_size * multiplier);
		assert(fcbbuf[i] == imgbuf[imgbufidx]);
	}

	// inspect the disk state right below this (should be in memory buffer ONLY)
	BYTE *diskbuf = malloc((cluster_size * (multiplier + 1)) * sizeof(BYTE));
	if (diskbuf == NULL) {
		// xxx cleanup
		return -1;
	}

	WORD start_cluster3 = fh3.start_cluster;
	int diskres = read_data(start_cluster3, diskbuf, multiplier + 1);
	assert(diskres == multiplier + 1);

	for (int i = 0; i < rem; i++) {
		assert(imgbuf[i] == diskbuf[i]);
	}

	// try b_close and inspect everything again.
	TPRINT("Trying to close %d.", fd);

	// try closing the file
	if ((ret = try_b_io_close(fd3)), ret != MFS_SUCCESS) {
		ERR(ret, "Failed to b_close(). Exiting test...");
	}

	diskres = read_data(start_cluster3, diskbuf, multiplier + 1);
	assert(diskres == multiplier + 1);
	for (int i = dirtystart; i < newidx; i++) {
		int start3 = multiplier * cluster_size;
		assert(diskbuf[i + start3] == (BYTE)MAX_BYTE);
	}

	// low-level: restore the data and write it back to disk
	for (int i = dirtystart; i < newidx; i++) {
		int start3 = multiplier * cluster_size;
		diskbuf[i + start3] = imgbuf[i + start3];
	}

	diskres = write_data(start_cluster3, diskbuf, multiplier + 1);
	assert(diskres == multiplier + 1);

	// finally try to open with b_io again and read back entire image:
	memset(testbuf, 0, fsize);

	TPRINT("START: open with O_CREAT");

	if ((fd3 = try_b_io_open(fname3, O_CREAT, fd3)), fd3 < 0) {
		TPRINT("FAILED: open with O_CREAT: %s", fname3);
		TEST_TEARDOWN("TEST_B_io", fd3);
		ERR(fd2, "Open expected to succeed");
	}

	TPRINT("PASSED: open with O_CREAT");

	if ((ret = try_b_io_read(fd3, (char *)testbuf, fsize)), ret < 0) {
		TPRINT("SYSTEM FAILURE\nVariables were:\n"
			   "fd3: %d\nbuf: %s\nfsize: %d.",
			   fd3, testbuf, fsize);
		ERR(MFS_FAILURE, "Failed to b_read(). System exiting...");
	}
	assert((DWORD)ret == fsize);

	// calculate how much should be in b_io's buffer:
	int inbuf = fsize % CLUSTER_SIZE(vcb);
	int clusters3 = fsize / CLUSTER_SIZE(vcb);
	fcbbuf = fcbArray[fd3].buf;
	fh3 = fcbArray[fd3].fh;

	assert(fcbArray[fd3].loc == clusters3);
	assert(fcbArray[fd3].index == inbuf);

	for (int i = 0; i < inbuf; i++) {
		int start3 = clusters3 * CLUSTER_SIZE(vcb);
		DPRINT("start3: %d", start3);
		DPRINT("imgbuf[%d] byte: 0x%02x", start3 + i, imgbuf[start3 + i]);
		DPRINT("testbuf[%d] byte: 0x%02x", start3 + i, testbuf[start3 + i]);
		DPRINT("fcbbuf[%d] byte: 0x%02x", i, (BYTE)fcbbuf[i]);

		assert(imgbuf[start3 + i] == (BYTE)fcbbuf[i]);
		assert(testbuf[start3 + i] == imgbuf[start3 + i]);
	}

	// close b_io fd to do low-level manipulations and confirm correctness
	// afterwards
	if ((ret = try_b_io_close(fd3)), ret != MFS_SUCCESS) {
		ERR(ret, "Failed to b_close(). Exiting test...");
	}

	// confirm everything matches image
	diskbuf =
		realloc(diskbuf, BYTES_TO_CLUSTERS(vcb, fsize) * CLUSTER_SIZE(vcb));
	memset(diskbuf, 0, BYTES_TO_CLUSTERS(vcb, fsize) * CLUSTER_SIZE(vcb));
	diskres = read_data(start_cluster3, diskbuf, INVALID_WORD);
	if (inbuf > 0) {
		clusters3++;
	}
	assert(diskres == clusters3);

	for (DWORD i = 0; i < fsize; i++) {
		int start3 = multiplier * cluster_size;
		DPRINT("TEST_B_io: start3 (multiplier*cluster_size) = %d", start3);
		DPRINT("imgbuf[%d] byte: 0x%02x", i, imgbuf[i]);
		DPRINT("testbuf[%d] byte: 0x%02x", i, testbuf[i]);
		DPRINT("diskbuf[%d] byte: 0x%02x", i, diskbuf[i]);

		assert(imgbuf[i] == testbuf[i]);
		assert(imgbuf[i] == diskbuf[i]);
	}

	// we should be able to write some bytes to the end and everything go OK.
	BYTE randbytes[offset];
	for (int i = 0; i < offset; i++) {
		randbytes[i] = (BYTE)MAX_BYTE;
	}

	// open b_io after low-level manipulations
	if ((fd3 = try_b_io_open(fname3, O_CREAT, fd3)), fd3 < 0) {
		TPRINT("FAILED: open with O_CREAT: %s", fname3);
		TEST_TEARDOWN("TEST_B_io", fd3);
		ERR(fd2, "Open expected to succeed");
	}

	// read the entire filesize to seek to EOF
	if ((ret = try_b_io_read(fd3, (char *)testbuf, fsize)), ret < 0) {
		TPRINT("SYSTEM FAILURE\nVariables were:\n"
			   "fd3: %d\nbuf: %s\nfsize: %d.",
			   fd3, testbuf, fsize);
		ERR(MFS_FAILURE, "Failed to b_read(). System exiting...");
	}
	assert((DWORD)ret == fsize);

	if ((ret = try_b_io_write(fd3, (char *)randbytes, offset)), ret < 0) {
		TPRINT("SYSTEM FAILURE\nVariables were:\n"
			   "fd3: %d\nbuf: %s\noffset: %d.",
			   fd3, randbytes, offset);
		ERR(MFS_FAILURE, "Failed to b_write(). System exiting...");
	}

	// finally exit and confirm disk is good
	if ((ret = try_b_io_close(fd3)), ret != MFS_SUCCESS) {
		ERR(ret, "Failed to b_close(). Exiting test...");
	}

	diskbuf = realloc(diskbuf, BYTES_TO_CLUSTERS(vcb, fsize + offset) *
								   CLUSTER_SIZE(vcb));
	diskres = read_data(start_cluster3, diskbuf, INVALID_WORD);
	for (int i = 0; i < offset; i++) {
		assert(diskbuf[i + fsize] == (BYTE)MAX_BYTE);
	}

	// low-level: modify disk significantly under b_io and make sure it's
	// reflected on another open
	BYTE maxbytes[cluster_size * 2];
	for (int i = 0; i < cluster_size; i++) {
		maxbytes[i] = (BYTE)MAX_BYTE;
	}

	diskres = write_data(start_cluster3, maxbytes, 2);
	assert(diskres == 2);

	if ((fd3 = try_b_io_open(fname3, O_CREAT, fd3)), fd3 < 0) {
		TPRINT("FAILED: open with O_CREAT: %s", fname3);
		TEST_TEARDOWN("TEST_B_io", fd3);
		ERR(fd2, "Open expected to succeed");
	}

	fcbbuf = fcbArray[fd3].buf;
	for (int i = 0; i < cluster_size; i++) {
		assert((BYTE)fcbbuf[i] == (BYTE)MAX_BYTE);
	}

	testbuf = realloc(testbuf, cluster_size);
	memset(testbuf, 0, cluster_size);

	if ((ret = try_b_io_read(fd3, (char *)testbuf, cluster_size)), ret < 0) {
		TPRINT("SYSTEM FAILURE\nVariables were:\n"
			   "fd3: %d\nbuf: %s\ncluster_size: %d.",
			   fd3, testbuf, cluster_size);
		ERR(MFS_FAILURE, "Failed to b_read(). System exiting...");
	}

	for (int i = 0; i < cluster_size; i++) {
		assert(testbuf[i] == MAX_BYTE);
	}

	// XXX Should we have advanced after that last read? When we take the entire
	// buffer?
	DPRINT("fcbArray[%d].loc: %d", fd3, fcbArray[fd3].loc);
	assert(fcbArray[fd3].loc == 0);
	assert(fcbArray[fd3].index == cluster_size);

	// next in-memory buffer in b_io
	fcbbuf = fcbArray[fd3].buf;
	for (int i = 0; i < cluster_size; i++) {
		assert((BYTE)fcbbuf[i] == (BYTE)MAX_BYTE);
	}

	// finally, exit and done testing
	// try closing the file
	if ((ret = try_b_io_close(fd3)), ret != MFS_SUCCESS) {
		ERR(ret, "Failed to b_close(). Exiting test...");
	}

	// try exiting b_io
	if ((ret = try_b_io_exit()), ret != MFS_SUCCESS) {
		TEST_TEARDOWN("TEST_B_io", ret);
		ERR(ret, "Failed to b_exit(). Exiting test...");
	}

	TPRINT("TEST_B_io: PASSED stage 3");

	// cleanup:
	free(imgbuf);
	free(testbuf);
	free(edgebuf);
	free(diskbuf);
	free(buf);
	free(buf2);
	free(my_file);

	TEST_TEARDOWN("TEST_B_io", ret);

	return ret;
}

fdDir *try_fs_opendir(const char *pathname, const char *actual_name) {
	TPRINT("ENTERING: try_fs_opendir(%s).", pathname);
	fdDir *my_dir;
	if ((my_dir = fs_opendir(pathname)), my_dir == NULL) {
		return NULL;
	}
	// ensure every structure has the correct info when using fs_opendir
	// fs_diriteminfo check
	assert(my_dir->directory->filesize != 0);
	assert(my_dir->directory->attr == 0x4);
	assert(my_dir->di->attr == DIR_ATTR);
	assert(my_dir->di->d_reclen == my_dir->directory->reclen);

	// DIRENT check
	size_t name_len = strlen(actual_name);
	for (size_t i = 0; i < name_len; ++i) {
		TPRINT("my_dir->di->d_name[%zu]: \"%c\".", i, my_dir->di->d_name[i]);
		assert(my_dir->di->d_name[i] == actual_name[i]);
	}
	assert(my_dir->dirEntryPosition == 0);

	DDUMP(my_dir->directory, my_dir->directory->filesize, "try_fs_opendir()");

	TPRINT("PASSED: try_fs_opendir(%s). Exiting function...", pathname);
	return my_dir;
}

int try_fs_readdir(fdDir *my_dir, int pos, char *test_name) {
	TPRINT("INCREMENTING: try_fs_readir(%s).",
		   (char *)my_dir->directory->filename);
	if ((my_dir->di = fs_readdir(my_dir)), my_dir->di == NULL) {
		TPRINT("FAILED: fd_readdir(%s). Exiting test...", my_dir->di->d_name);
		ERR(MFS_FAILURE, "Failed fd_readdir inside try_fs_readdir().");
	}

	// validate
	assert(my_dir->dirEntryPosition == pos);
	size_t len = strlen(test_name);
	for (size_t i = 0; i < len; ++i) {
		TPRINT("my_dir->di->d_name[i]: \"%c\".", my_dir->di->d_name[i]);
		TPRINT("test_name[i]: \"%c\".", test_name[i]);
		assert(my_dir->di->d_name[i] == test_name[i]);
	}

	return MFS_SUCCESS;
}

int TEST_OpenDir(void) {
	int ret;
	TEST_SETUP("TEST_OpenDir", ret);

	char *pathname = "/test";
	char *actual_name = "test"; // for strcmp later
	mode_t mode = 0x41ed;
	if ((ret = fs_mkdir(pathname, mode)), ret < 0) {
		TPRINT("Failed to fs_mkdir(%s, %du). Exiting test...", pathname, mode);
		TEST_TEARDOWN("Test_OpenDir", ret);
		ERR(ret, "Failed to fs_mkdir().");
	}

	pathname = "/foo";
	actual_name = "foo"; // for strcmp later
	mode = 0x41ed;
	if ((ret = fs_mkdir(pathname, mode)), ret < 0) {
		TPRINT("Failed to fs_mkdir(%s, %du). Exiting test...", pathname, mode);
		TEST_TEARDOWN("Test_OpenDir", ret);
		ERR(ret, "Failed to fs_mkdir().");
	}

	pathname = "/bar";
	actual_name = "bar"; // for strcmp later
	mode = 0x41ed;
	if ((ret = fs_mkdir(pathname, mode)), ret < 0) {
		TPRINT("Failed to fs_mkdir(%s, %du). Exiting test...", pathname, mode);
		TEST_TEARDOWN("Test_OpenDir", ret);
		ERR(ret, "Failed to fs_mkdir().");
	}

	fdDir *my_dir;
	pathname = "/";
	actual_name = "/";
	if ((my_dir = try_fs_opendir("/", actual_name)), my_dir == NULL) {
		TPRINT("Failed to try_fs_opendir(%s). Exiting test...", pathname);
		TEST_TEARDOWN("Test_OpenDir", ret);
		ERR(ret, "Failed to try_fs_opendir().");
	}

	TPRINT("Successful try_fs_opendir(%s).", pathname);

	TPRINT("STARTING: try_fs_readdir(%s).", pathname);
	// should be  `..`
	char *expected = "..";
	size_t pos = 1;
	if ((ret = try_fs_readdir(my_dir, pos, expected)), ret != MFS_SUCCESS) {
		TPRINT("Failed to try_fs_readdir(%s). Exiting test...",
			   (char *)my_dir->directory->filename);
		TEST_TEARDOWN("Test_OpenDir", ret);
		ERR(ret, "Failed to try_fs_opendir().");
	}
	assert(my_dir->dirEntryPosition == 1);
	TPRINT("my_dir->dir->d_name: \"%s\".", my_dir->di->d_name);
	assert(strcmp(my_dir->di->d_name, "..") == 0);

	TPRINT("PASSED: reading \"..\" entry of \"/\"");

	expected = "test";
	pos = 2;
	if ((ret = try_fs_readdir(my_dir, pos, expected)), ret != MFS_SUCCESS) {
		TPRINT("Failed to try_fs_readdir(%s). Exiting test...",
			   (char *)my_dir->directory->filename);
		TEST_TEARDOWN("Test_OpenDir", ret);
		ERR(ret, "Failed to try_fs_opendir().");
	}

	expected = "foo";
	pos = 3;
	if ((ret = try_fs_readdir(my_dir, pos, expected)), ret != MFS_SUCCESS) {
		TPRINT("Failed to try_fs_readdir(%s). Exiting test...",
			   (char *)my_dir->directory->filename);
		TEST_TEARDOWN("Test_OpenDir", ret);
		ERR(ret, "Failed to try_fs_opendir().");
	}

	TPRINT("PASSED: reading \"%s\" entry of \"%s\"", expected, pathname);

	expected = "bar";
	pos = 4;
	if ((ret = try_fs_readdir(my_dir, pos, expected)), ret != MFS_SUCCESS) {
		TPRINT("Failed to try_fs_readdir(%s). Exiting test...",
			   (char *)my_dir->directory->filename);
		TEST_TEARDOWN("Test_OpenDir", ret);
		ERR(ret, "Failed to try_fs_opendir().");
	}

	TPRINT("PASSED: reading \"%s\" entry of \"%s\"", expected, pathname);

	TPRINT("Successful try_fs_readdir(%s).", pathname);

	pathname = "/test/dir";
	actual_name = "dir"; // for strcmp later
	mode = 0;

	TPRINT("STARTING: fs_mkdir(%s).", pathname);
	if ((ret = fs_mkdir(pathname, mode)), ret < 0) {
		TPRINT("Failed to fs_mkdir(%s, %du). Exiting test...", pathname, mode);
		TEST_TEARDOWN("Test_OpenDir", ret);
		ERR(ret, "Failed to fs_mkdir().");
	}

	free(my_dir);
	TPRINT("ENTERING: try_fs_opendir(%s).", pathname);
	if ((my_dir = try_fs_opendir(pathname, actual_name)), my_dir == NULL) {
		TPRINT("Failed to try_fs_opendir(%s). Exiting test...", pathname);
		TEST_TEARDOWN("Test_OpenDir", ret);
		ERR(ret, "Failed to try_fs_opendir().");
	}

	TPRINT("Successful try_fs_opendir(%s).", pathname);

	free(my_dir);
	pathname = "/test";
	actual_name = "test";
	if ((my_dir = try_fs_opendir(pathname, actual_name)), my_dir == NULL) {
		TPRINT("Failed to try_fs_opendir(%s). Exiting test...", pathname);
		TEST_TEARDOWN("Test_OpenDir", ret);
		ERR(ret, "Failed to try_fs_opendir().");
	}

	DDUMP(my_dir->directory, my_dir->directory->filesize, "test");

	free(my_dir);
	pathname = "/foo";
	actual_name = "foo";
	if ((my_dir = try_fs_opendir(pathname, actual_name)), my_dir == NULL) {
		TPRINT("Failed to try_fs_opendir(%s). Exiting test...", pathname);
		TEST_TEARDOWN("Test_OpenDir", ret);
		ERR(ret, "Failed to try_fs_opendir().");
	}

	DDUMP(my_dir->directory, my_dir->directory->filesize, "foo");

	free(my_dir);
	pathname = "/bar";
	actual_name = "bar";
	if ((my_dir = try_fs_opendir(pathname, actual_name)), my_dir == NULL) {
		TPRINT("Failed to try_fs_opendir(%s). Exiting test...", pathname);
		TEST_TEARDOWN("Test_OpenDir", ret);
		ERR(ret, "Failed to try_fs_opendir().");
	}

	DDUMP(my_dir->directory, my_dir->directory->filesize, "bar");

	DDUMP(rootfs, rootfs->filesize, "rootfs");

	TEST_TEARDOWN("Test_OpenDir", ret);
	return ret;
}

int TEST_B_cp(void) {
	int ret;
	TEST_SETUP("TEST_B_cp", ret);

	// START: TEST A TOUCHED FILE
	TPRINT("TEST_B_cp: START: Touched file");
	b_io_fd fdtouch1;
	b_io_fd fdtouch2;
	b_io_fd fdtouch3; // nested

	fs_mkdir("dir1", 0);

	b_init();

	fdtouch1 = b_open("touch1", O_WRONLY | O_CREAT);
	DPRINT("fdtouch1: %d", fdtouch1);
	b_close(fdtouch1);

	int find1 = find_in_directory(rootfs, "touch1");
	DPRINT("find1: %d", find1);
	assert(rootfs[find1].start_cluster == INVALID_WORD);

	fdtouch1 = b_open("touch1", O_RDONLY);
	fdtouch2 = b_open("touch2", O_WRONLY | O_CREAT | O_TRUNC);
	fdtouch3 = b_open("/dir1/touch3", O_WRONLY | O_CREAT | O_TRUNC);

	find1 = find_in_directory(rootfs, "touch1");
	DPRINT("find1: %d", find1);

	const int BUFFERLEN = 200;
	char buf1[BUFFERLEN];

	int readcnt1 = 0;
	do {
		readcnt1 = b_read(fdtouch1, buf1, BUFFERLEN);
		b_write(fdtouch2, buf1, readcnt1);
		b_write(fdtouch3, buf1, readcnt1);
	} while (readcnt1 == BUFFERLEN);

	b_close(fdtouch1);
	b_close(fdtouch2);
	b_close(fdtouch3);

	int find2 = find_in_directory(rootfs, "touch2");
	DPRINT("find2: %d", find2);
	assert(rootfs[find2].start_cluster == INVALID_WORD);

	fs_setcwd("dir1");

	int find3 = find_in_directory(cwd, "touch3");
	DPRINT("find3: %d", find3);
	assert(cwd != NULL);
	assert(cwd[find3].start_cluster == INVALID_WORD);

	fs_setcwd("/");
	assert(rootfs == cwd);

	b_exit();
	TPRINT("TEST_B_cp: PASSED: Touched file");
	// PASSED: TEST A TOUCHED FILE

	// START: TEST A CREATED FILE WITH DATA
	TPRINT("TEST_B_cp: START: Created file");
	b_io_fd fdcreate1;
	b_io_fd fdcreate2;
	b_io_fd fdcreate3; // nested

	// Try writing an image to our file:
	const char *path = "amd-minimal-wallpaper.png";
	FILE *fh = fopen(path, "rb");
	if (fh == NULL) {
		TEST_TEARDOWN("TEST_B_io", MFS_FAILURE);
		ERR(MFS_FAILURE, "Failed to open image");
	}

	// seek to end to get size
	fseek(fh, 0, SEEK_END);
	int fsize = ftell(fh);
	rewind(fh);

	char imgbuf[fsize];

	// read image bytes into our image buffer
	int bytes = fread(imgbuf, 1, fsize, fh);
	if (bytes != fsize) {
		fclose(fh);
		TEST_TEARDOWN("TEST_B_cd", MFS_FAILURE);
		ERR(MFS_FAILURE, "fread failed");
	}

	b_init();

	// write and commit changes
	fdcreate1 = b_open("create1", O_WRONLY | O_CREAT);
	b_write(fdcreate1, imgbuf, fsize);
	b_close(fdcreate1);

	fdcreate1 = b_open("create1", O_RDONLY);
	fdcreate2 = b_open("create2", O_WRONLY | O_CREAT | O_TRUNC);
	fdcreate3 = b_open("/dir1/create3", O_WRONLY | O_CREAT | O_TRUNC);

	char buf2[BUFFERLEN];

	int readcnt2 = 0;
	int totalcnt2 = 0;
	do {
		readcnt2 = b_read(fdcreate1, buf2, BUFFERLEN);
		int writecnt2 = b_write(fdcreate2, buf2, readcnt2);
		// assert(readcnt2 == writecnt2);
		writecnt2 = b_write(fdcreate3, buf2, readcnt2);
		// assert(readcnt2 == writecnt2);
		totalcnt2 += readcnt2;
		DPRINT("readcnt2: %d", readcnt2);
		DPRINT("writecnt2: %d", writecnt2);
		DPRINT("totalcnt2: %d", totalcnt2);
		DPRINT("fdcreate1 filesize: %d", fcbArray[fdcreate1].fh.filesize);
		DPRINT("fdcreate2 filesize: %d", fcbArray[fdcreate2].fh.filesize);
		DPRINT("fdcreate3 filesize: %d", fcbArray[fdcreate3].fh.filesize);
	} while (totalcnt2 < fsize);
	assert(totalcnt2 == fsize);

	// save start cluster to load off disk after closing
	WORD start_create1 = fcbArray[fdcreate1].fh.start_cluster;
	WORD start_create2 = fcbArray[fdcreate2].fh.start_cluster;
	WORD start_create3 = fcbArray[fdcreate3].fh.start_cluster;

	b_close(fdcreate1);
	b_close(fdcreate2);
	b_close(fdcreate3);

	fdcreate1 = b_open("create1", O_RDONLY);
	fdcreate2 = b_open("create2", O_RDONLY);
	fdcreate3 = b_open("/dir1/create3", O_RDONLY);

	char bufcreate1[fsize];
	char bufcreate2[fsize];
	char bufcreate3[fsize];

	int readcnt3 = 0;
	readcnt3 = b_read(fdcreate1, bufcreate1, fsize);
	b_close(fdcreate1);
	DPRINT("fsize: %d", fsize);
	DPRINT("readcnt3: %d", readcnt3);
	assert(readcnt3 == fsize);
	readcnt3 = b_read(fdcreate2, bufcreate2, fsize);
	b_close(fdcreate2);
	DPRINT("fsize: %d", fsize);
	DPRINT("readcnt3: %d", readcnt3);
	assert(readcnt3 == fsize);
	readcnt3 = b_read(fdcreate3, bufcreate3, fsize);
	b_close(fdcreate3);
	DPRINT("fsize: %d", fsize);
	DPRINT("readcnt3: %d", readcnt3);
	assert(readcnt3 == fsize);

	// read off disk after closing
	char diskbuf1[BYTES_TO_CLUSTER_BYTES(vcb, fsize)];
	char diskbuf2[BYTES_TO_CLUSTER_BYTES(vcb, fsize)];
	char diskbuf3[BYTES_TO_CLUSTER_BYTES(vcb, fsize)];

	int diskres = read_data(start_create1, diskbuf1, INVALID_WORD);
	DPRINT("TEST_B_cp: first read_data returned %d", diskres);
	diskres = read_data(start_create2, diskbuf2, INVALID_WORD);
	diskres = read_data(start_create3, diskbuf3, INVALID_WORD);

	b_exit();

	for (int i = 0; i < fsize; i++) {
		DPRINT("imgbuf[%d] byte: 0x%02x", i, imgbuf[i]);
		DPRINT("diskbuf1[%d] byte: 0x%02x", i, diskbuf1[i]);
		DPRINT("bufcreate1[%d] byte: 0x%02x", i, bufcreate1[i]);
		DPRINT("bufcreate2[%d] byte: 0x%02x", i, bufcreate2[i]);
		DPRINT("bufcreate3[%d] byte: 0x%02x", i, bufcreate3[i]);

		assert(imgbuf[i] == diskbuf1[i]);
		assert(diskbuf1[i] == diskbuf2[i]);
		assert(diskbuf2[i] == diskbuf3[i]);
		assert(diskbuf3[i] == bufcreate1[i]);
		assert(bufcreate1[i] == bufcreate2[i]);
		assert(bufcreate2[i] == bufcreate3[i]);
	}

	TPRINT("TEST_B_cp: PASSED: Created file");
	// PASSED: TEST A CREATED FILE WITH DATA

	// START: TEST A DIRECTORY
	TPRINT("TEST_B_cp: START: Directory");
	b_init();
	b_io_fd fddir = b_open("dir1", O_RDWR | O_CREAT);
	assert(fddir == INVALID_FD);
	b_exit();
	TPRINT("TEST_B_cp: PASSED: Directory");
	// PASSED: TEST A DIRECTORY

	// START: TEST COMPLEX
	// xxx implement
	// PASSED: TEST COMPLEX

	TEST_TEARDOWN("TEST_B_cp", ret);
	return ret;
}

int TEST_Fs_MvRmDel(void) {
	int ret;
	TEST_SETUP("TEST_Fs_MvRmDel", ret);

	char *pathname = "/test";
	char *actual_name = "test"; // for strcmp later
	mode_t mode = 0x41ed;
	if ((ret = fs_mkdir(pathname, mode)), ret < 0) {
		TPRINT("Failed to fs_mkdir(%s, %du). Exiting test...", pathname, mode);
		TEST_TEARDOWN("Test_Fs_MvRmDel", ret);
		ERR(ret, "Failed to fs_mkdir().");
	}

	pathname = "/foo";
	actual_name = "foo"; // for strcmp later
	mode = 0x41ed;
	if ((ret = fs_mkdir(pathname, mode)), ret < 0) {
		TPRINT("Failed to fs_mkdir(%s, %du). Exiting test...", pathname, mode);
		TEST_TEARDOWN("Test_Fs_MvRmDel", ret);
		ERR(ret, "Failed to fs_mkdir().");
	}

	pathname = "/bar";
	actual_name = "bar"; // for strcmp later
	mode = 0x41ed;
	if ((ret = fs_mkdir(pathname, mode)), ret < 0) {
		TPRINT("Failed to fs_mkdir(%s, %du). Exiting test...", pathname, mode);
		TEST_TEARDOWN("Test_Fs_MvRmDel", ret);
		ERR(ret, "Failed to fs_mkdir().");
	}

	pathname = "/test/dir";
	actual_name = "dir"; // for strcmp later
	mode = 0x41ed;
	if ((ret = fs_mkdir(pathname, mode)), ret < 0) {
		TPRINT("Failed to fs_mkdir(%s, %du). Exiting test...", pathname, mode);
		TEST_TEARDOWN("Test_Fs_MvRmDel", ret);
		ERR(ret, "Failed to fs_mkdir().");
	}

	char *destname = "/dir";
	TPRINT("Trying fs_mv(%s, %s).", pathname, destname);
	if ((ret = fs_mv(pathname, destname)), ret < 0) {
		TPRINT("Failed to fs_mv(%s, %s). Exiting test...", pathname, destname);
		TEST_TEARDOWN("Test_Fs_MvRmDel", ret);
		ERR(ret, "Failed to fs_mv().");
	}

	fdDir *dir_dir;
	/*
	// try to wrongfully open /test/dir after we moved dir to root
	if ((dir_dir = try_fs_opendir(pathname, actual_name)), dir_dir != NULL) {
		TPRINT("Incorrect success on try_fs_opendir(%s, %s). Exiting test...",
			   pathname, actual_name);
		TEST_TEARDOWN("Test_Fs_MvRmDel", ret);
		ERR(ret, "Incorrect success on try_fs_opendir().");
	}

	free(dir_dir);*/

	// try to open /dir now that we've moved it to root
	if ((dir_dir = try_fs_opendir(destname, actual_name)), dir_dir == NULL) {
		TPRINT("Failed to try_fs_opendir(%s, %s). Exiting test...", destname,
			   actual_name);
		TEST_TEARDOWN("Test_Fs_MvRmDel", ret);
		ERR(ret, "Failed to try_fs_opendir().");
	}

	fdDir *dir_root;
	pathname = "/";
	actual_name = "/";
	if ((dir_root = try_fs_opendir(pathname, actual_name)), dir_root == NULL) {
		TPRINT("Failed to try_fs_opendir(%s, %s). Exiting test...", pathname,
			   actual_name);
		TEST_TEARDOWN("Test_Fs_MvRmDel", ret);
		ERR(ret, "Failed to try_fs_opendir().");
	}

	fdDir *dir_test;
	pathname = "/test";
	actual_name = "test";
	if ((dir_test = try_fs_opendir(pathname, actual_name)), dir_test == NULL) {
		TPRINT("Failed to try_fs_opendir(%s, %s). Exiting test...", pathname,
			   actual_name);
		TEST_TEARDOWN("Test_Fs_MvRmDel", ret);
		ERR(ret, "Failed to try_fs_opendir().");
	}

	pathname = "/dir";
	destname = "/foo/dir";
	TPRINT("Trying fs_mv(%s, %s).", pathname, destname);
	if ((ret = fs_mv(pathname, destname)), ret < 0) {
		TPRINT("Failed to fs_mv(%s, %s). Exiting test...", pathname, destname);
		TEST_TEARDOWN("Test_Fs_MvRmDel", ret);
		ERR(ret, "Failed to fs_mv().");
	}

	fdDir *dir_foo;
	pathname = "/foo";
	actual_name = "foo";
	if ((dir_foo = try_fs_opendir(pathname, actual_name)), dir_foo == NULL) {
		TPRINT("Failed to try_fs_opendir(%s, %s). Exiting test...", pathname,
			   actual_name);
		TEST_TEARDOWN("Test_Fs_MvRmDel", ret);
		ERR(ret, "Failed to try_fs_opendir().");
	}

	free(dir_dir);
	pathname = "/foo/dir";
	actual_name = "dir";
	if ((dir_dir = try_fs_opendir(pathname, actual_name)), dir_dir == NULL) {
		TPRINT("Failed to try_fs_opendir(%s, %s). Exiting test...", pathname,
			   actual_name);
		TEST_TEARDOWN("Test_Fs_MvRmDel", ret);
		ERR(ret, "Failed to try_fs_opendir().");
	}

	pathname = "/bar";
	destname = "/foo/dir/bar";
	TPRINT("Trying fs_mv(%s, %s).", pathname, destname);
	if ((ret = fs_mv(pathname, destname)), ret < 0) {
		TPRINT("Failed to fs_mv(%s, %s). Exiting test...", pathname, destname);
		TEST_TEARDOWN("Test_Fs_MvRmDel", ret);
		ERR(ret, "Failed to fs_mv().");
	}

	fdDir *dir_bar;
	pathname = "/foo/dir/bar";
	actual_name = "bar";
	if ((dir_bar = try_fs_opendir(pathname, actual_name)), dir_bar == NULL) {
		TPRINT("Failed to try_fs_opendir(%s, %s). Exiting test...", pathname,
			   actual_name);
		TEST_TEARDOWN("Test_Fs_MvRmDel", ret);
		ERR(ret, "Failed to try_fs_opendir().");
	}

	free(dir_dir);
	pathname = "/foo/dir";
	actual_name = "dir";
	if ((dir_dir = try_fs_opendir(pathname, actual_name)), dir_dir == NULL) {
		TPRINT("Failed to try_fs_opendir(%s, %s). Exiting test...", pathname,
			   actual_name);
		TEST_TEARDOWN("Test_Fs_MvRmDel", ret);
		ERR(ret, "Failed to try_fs_opendir().");
	}

	free(dir_foo);
	pathname = "/foo";
	actual_name = "foo";
	if ((dir_foo = try_fs_opendir(pathname, actual_name)), dir_foo == NULL) {
		TPRINT("Failed to try_fs_opendir(%s, %s). Exiting test...", pathname,
			   actual_name);
		TEST_TEARDOWN("Test_Fs_MvRmDel", ret);
		ERR(ret, "Failed to try_fs_opendir().");
	}

	TPRINT("Successful TEST_FsMvRmDel.");

	TEST_TEARDOWN("TEST_Fs_MvRmDel", ret);
	return ret;
}

int TEST_Mock1() {
	int ret;
	TEST_SETUP("TEST_Mock: BEGIN: Stage 1 - Simple", ret);

	char *lsargv[] = {"ls", NULL};
	cmd_ls(1, lsargv);

	TPRINT("START: mkdir: foo");
	fs_mkdir("foo", 0777);
	TPRINT("PASSED: mkdir: foo");

	TPRINT("START: setcwd: foo");
	fs_setcwd("foo");
	TPRINT("PASSED: setcwd: foo");

	TPRINT("START: mkdir: bar (/foo/bar/)");
	fs_mkdir("bar", 0777);
	TPRINT("PASSED: mkdir: boo (/foo/bar/)");

	TEST_TEARDOWN("TEST_Mock: PASSED: Stage 1 - Simple", ret);

	// delete our filesystem, because we want a fresh copy
	if (remove("myfs") != 0) {
		return -1;
	}

	TEST_SETUP("TEST_Mock: BEGIN: Stage 2 - Complex", ret);

	fs_mkdir("foo", 0777);
	fs_mkdir("bar", 0777);
	fs_mkdir("test", 0777);
	fs_mkdir("fi", 0777);
	fs_mkdir("hi", 0777);

	cmd_ls(1, lsargv);

	fs_setcwd("test");

	fs_mkdir("hi", 0777);
	fs_mkdir("test", 0777);
	fs_mkdir("li", 0777);

	fs_setcwd("test");

	fs_setcwd("/");
	const int DIR_NUM = 25;

	char s21[256] = "a";
	for (int i = 0; i < DIR_NUM; i++) {
		TPRINT("Directory name: %s", s21);
		fs_mkdir(s21, 0777);
		strcat(s21, "a");
	}

	fs_setcwd("a");
	char s22[256] = "a";
	for (int i = 0; i < DIR_NUM; i++) {
		TPRINT("Directory name: %s", s22);
		fs_mkdir(s22, 0777);
		strcat(s22, "a");
	}

	fs_setcwd("a");
	char s23[256] = "a";
	for (int i = 0; i < DIR_NUM; i++) {
		TPRINT("Directory name: %s", s23);
		fs_mkdir(s23, 0777);
		strcat(s23, "a");
	}

	fs_setcwd("a");
	fs_mkdir("a", 0777);
	fs_mkdir("b", 0777);
	fs_mkdir("c", 0777);
	fs_mkdir("d", 0777);
	fs_mkdir("e", 0777);
	cmd_ls(1, lsargv);

	fs_setcwd("a");
	fs_mkdir("a", 0777);
	fs_mkdir("b", 0777);
	fs_mkdir("c", 0777);
	fs_mkdir("d", 0777);
	fs_mkdir("e", 0777);
	cmd_ls(1, lsargv);

	fs_setcwd("a");
	fs_mkdir("a", 0777);
	fs_mkdir("b", 0777);
	fs_mkdir("c", 0777);
	fs_mkdir("d", 0777);
	fs_mkdir("e", 0777);
	cmd_ls(1, lsargv);

	TEST_TEARDOWN("TEST_Mock: PASSED: Stage 2 - Complex", ret);

	return ret;
}

int MOCK_Final() {
	int retVal;

	/* RUNOPTIONS (default):
	 * 	argv0: *program name*
	 * 	argv1: SampleVolume
	 * 	argv2: 10000000
	 * 	argv3: 512
	 */
	char *filename = "SampleVolume";
	uint64_t volumeSize = 10000000;
	uint64_t blockSize = 512;

	retVal = startPartitionSystem(filename, &volumeSize, &blockSize);
	printf("Opened %s, Volume Size: %llu;  BlockSize: %llu; Return %d\n",
		   filename, (ull_t)volumeSize, (ull_t)blockSize, retVal);

	if (retVal != PART_NOERROR) {
		printf("Start Partition Failed:  %d\n", retVal);
		return (retVal);
	}

	retVal = initFileSystem(volumeSize / blockSize, blockSize);

	if (retVal != 0) {
		printf("Initialize File System Failed:  %d\n", retVal);
		closePartitionSystem();
		return (retVal);
	}

	/* BEGIN: MOCK */
	char *ls0argv[] = {"ls", NULL};
	char *cd0argv[] = {"/", NULL};

	char *md11argv[] = {"md", "/dir", NULL};
	char *md12argv[] = {"md", "/mydir", NULL};
	char *md13argv[] = {"md", "/testdir", NULL};
	char *md14argv[] = {"md", "/csc415_filesystem_final", NULL};

	char *md21argv[] = {"md", "/mydir/a", NULL};
	char *md22argv[] = {"md", "/mydir/b", NULL};
	char *md23argv[] = {"md", "/mydir/c", NULL};
	char *md24argv[] = {"md", "/mydir/foo", NULL};
	char *md25argv[] = {"md", "/mydir/bar", NULL};

	char *md31argv[] = {"md", "/mydir/foo/hello_prof_bierman", NULL};
	char *md32argv[] = {"md", "/mydir/foo/x", NULL};
	char *md33argv[] = {"md", "/mydir/y", NULL};
	char *md34argv[] = {"md", "/mydir/z", NULL};

	char *fh1argv[] = {"cp2fs", "Makefile", "/Makefile", NULL};

	// char *cd2argv[] = {"/mydir/bar", NULL};
	char *fh2argv[] = {"cp2fs", "README.md", "/mydir/bar/README.md", NULL};

	// char *cd3argv[] = {"/mydir/foo/hello_prof_bierman", NULL};
	char *fh3argv[] = {
		"cp2fs", "amd-minimal-wallpaper.png",
		"/mydir/foo/hello_prof_bierman/amd-minimal-wallpaper.png", NULL};

	// /dir
	cmd_md(2, md11argv);

	// /mydir
	cmd_md(2, md12argv);

	// cmd_ls(1, ls0argv);

	// /Makefile
	cmd_cp2fs(3, fh1argv);

	// /mydir/a
	cmd_md(2, md21argv);

	// /mydir/b
	cmd_md(2, md22argv);

	// /mydir/c
	cmd_md(2, md23argv);

	// /testdir
	cmd_md(2, md13argv);

	// /mydir/foo
	cmd_md(2, md24argv);

	// /mydir/foo/x
	cmd_md(2, md32argv);

	// /mydir/bar
	cmd_md(2, md25argv);

	// /mydir/bar/README.md
	// fs_setcwd("/mydir/bar");
	cmd_cp2fs(3, fh2argv);
	// fs_setcwd("/");

	// /mydir/y
	cmd_md(2, md33argv);

	// /mydir/z
	cmd_md(2, md34argv);

	// /mydir/foo/hello_prof_bierman
	cmd_md(2, md31argv);

	// /mydir/foo/hello_prof_bierman/amd-minimal-wallpaper.png
	// fs_setcwd("/mydir/foo/hello_prof_bierman");
	cmd_cp2fs(3, fh3argv);
	// fs_setcwd("/");

	// /csc415_filesystem_final
	cmd_md(2, md14argv);
	/* END: MOCK */

	exitFileSystem();
	closePartitionSystem();

	return 0;
}
