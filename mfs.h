/**************************************************************
* GitHub-Name:: code-Wolfe, cheeto2003, agge3, kpowkitty
* Project:: Basic File System
*
* File:: mfs.h
*
* Description::
*	This is the file system interface.
*	This is the interface needed by the driver to interact with
*	your filesystem.
*
**************************************************************/

#ifndef _MFS_H
#define _MFS_H

#include "api.h"
#include "fat.h"
#include "path.h"
#include "types.h"

#include <fcntl.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

#include <dirent.h>
#define FT_REGFILE DT_REG
#define FT_DIRECTORY DT_DIR
#define FT_LINK DT_LNK

#ifndef uint64_t
typedef u_int64_t uint64_t;
#endif
#ifndef uint32_t
typedef u_int32_t uint32_t;
#endif

#define RM_DIR 0
#define RM_FH 1
#define RM_RECURSE 2

// XXX forward declaration
typedef struct Context Context;

/**
 * @struct fs_diriteminfo
 * This structure is returned by fs_readdir to provide the caller with
 * information about each file as it iterates through a directory.
 *
 * @var unsigned short d_reclen		Length of this record.
 *
 * @var BYTE attr					DIR_ATTR for dir (0x4) or 0 for file
 *
 * @var char d_name[255]			Filename max filename is 255 characters.
 */
typedef struct fs_diriteminfo {
	unsigned short d_reclen;
	BYTE attr;
	char d_name[256];
} fs_diriteminfo;

/**
 * @struct fdDir
 * This is a private structure used only by fs_opendir, fs_readdir, and
 * fs_closedir. Think of this like a file descriptor but for a directory - one
 * can only read from a directory. This structure helps you (the file system)
 * keep track of which directory entry you are currently processing so that
 * everytime the caller calls the function readdir, you give the next entry in
 * the directory.
 */
typedef struct fdDir {
	/**
	 * Length of this record.
	 */
	unsigned short d_reclen;

	/**
	 * Which directory entry position we are at in a directory vector.
	 */
	unsigned short dirEntryPosition;

	/**
	 * Pointer to the loaded directory we want to iterate.
	 */
	DIRENT *directory;

	/**
	 * Pointer to the structure we return from read.
	 */
	struct fs_diriteminfo *di;
} fdDir;

/**
 * Moves or copies a file/directory from source path to destination path.
 *
 * This function handles both move and copy operations for files and directories
 * in the filesystem. When copying, the source remains unchanged while a
 * duplicate is created at the destination. When moving, the source is removed
 * after being duplicated at the destination.
 *
 * @pre Both src and dest must be valid non-NULL path strings.
 * @pre The parent directory of dest must exist.
 * @pre The destination must not already exist.
 * @pre Source cannot be the root directory.
 *
 * @post If successful, the file/directory exists at the destination path.
 * @post If cp is 0 (move operation), the source no longer exists.
 * @post If cp is 1 (copy operation), the source remains unchanged.
 *
 * @param const char *src     Path to the source file or directory to be
 *                            moved/copied.
 *
 * @param const char *dest    Path to the destination where the file/directory
 *                            will be placed.
 *
 * @param int cp              Flag indicating operation type:
 *                            0 for move operation (source is removed)
 *                            1 for copy operation (source remains)
 *
 * @return int                MFS_SUCCESS on success, or
 *                            MFS_FAILURE with appropriate error message on
 *                            failure.
 */
int fs_mv(const char *src, const char *dest);

/**
 * Creates a directory from a given pathname and mode.
 *
 * This function creates a new directory at the specified path with the provided
 * permissions. It allocates disk space, initializes directory entries, and
 * links the new directory to its parent.
 *
 * @pre pathname must not be NULL and must be a valid path string.
 *
 * @pre The parent directory in the path must exist.
 *
 * @pre The directory to be created must not already exist.
 *
 * @post A new directory is created at the specified path.
 *
 * @post The directory contains "." and ".." entries, properly linked to itself
 *       and its parent.
 *
 * @param const char *pathname   The path where the directory will be created.
 * @param mode_t mode            POSIX permissions mode for the new directory.
 *
 * @return int                   MFS_SUCCESS on success,
 *                               MFS_FAILURE on error with appropriate message
 * logged.
 */
int fs_mkdir(const char *pathname, mode_t mode);

/**
 * Removes an empty directory from the filesystem.
 *
 * This function deletes a directory if it exists, is a directory, is empty,
 * and is not the current working directory.
 *
 * @pre pathname must not be NULL and must refer to an existing directory.
 * @pre The directory must be empty (containing only "." and ".." entries).
 * @pre The directory cannot be the root directory or current working directory.
 * @pre The directory cannot be "." or "..".
 *
 * @post The directory is removed from the filesystem.
 * @post The parent directory is updated to mark the entry as unused.
 * @post The directory's allocated clusters are released back to the filesystem.
 *
 * @param const char *pathname   The path to the directory to be removed.
 *
 * @return int                   MFS_SUCCESS on success,
 *                               MFS_FAILURE on error with message logged.
 */
int fs_rmdir(const char *pathname);

/* Directory vector iterator functions. */

/**
 * Initializes an fdDir structure to iterate over a given directory's vector.
 * Verifies that the given pathname is valid, and if successful, returns an
 * instantiated fdDir; this structure contains the necessary items for
 * later iteration with fs_readdir(). We use this for our
 * filesystem's `ls` command to open a directory and then iterate through the
 * directory vector, displaying all directory entries in the directory.
 *
 * @post fdDir is to be passed to fs_readdir, where it will replace fdDir's
 * contents with the next directory (if it exists). Caller is expected to free
 * when finished iterating.
 *
 * @param const char *pathname		The directory to iterate through.
 *
 * @return a valid fdDir structure upon success, or NULL on failure.
 */
fdDir *fs_opendir(const char *pathname);

/**
 * Iterates through a directory vector. It uses the information from fdDir to
 * find the next directory in the vector, updates its diriteminfo, and returns
 * the updated diriteminfo. Uses the first BYTE of directory->filename[0] to
 * decide:
 * 	(1) is this DIR_TERMINATE -> stop interating, we are at the end
 * 	(2) is this DIR_UNUSED -> skip this position
 * 	(3) is this a filename -> we found a valid file, return this position
 * This function is to be used in combination with fs_opendir() and
 * fs_closedir() to display a directory vector's contents upon a user call of
 * `ls`.
 *
 * @pre Expects a valid fdDir passed in, with valid file information. The fdDir
 * structure must hold the information of a DIRENT *, not a DIRENT.
 *
 * @post This function does nothing but iterate to the next valid position. It
 * is up to the caller what they do with this information. When the caller is
 * finished iterating, they are expected to call fs_closedir().
 *
 * @param fdDir *dirp		The valid fdDir structure containing the information
 * 							of the DIRENT * the caller wants to iterate through.
 *
 * @return While this function updates the parameter dirp->di inside, it also
 * returns it.
 */
fs_diriteminfo *fs_readdir(fdDir *dirp);

/**
 * Closes the iterator sequence. Once a user is finished iterating through a
 * dirvec, they are expected to call this function. Frees all memory associated
 * with the fdDir. This function does not need to write or read anything to
 * and from disk, as it is simply an iterator sequence and nothing more. To be
 * used at the end of `ls`, once we have successfully displayed all directories
 * in a dirvec.
 *
 * @pre	User is expected to pass in a valid, initiated fdDir.
 *
 * @param fdDir *dirp		The valid fdDir struct that was used to iterate
 * through a dirvec.
 *
 * @return MFS_SUCCESS on success or MFS_FAILURE on failure.
 */
int fs_closedir(fdDir *dirp);

/**
 * Gets the current working directory.
 * @param		char *pathname		to pass the current working directory into.
 * 				size_t size			the size of the given char *pathname
 * @return		int CODE			MFS_SUCCESS or ERR(CODE, MSG)
 */

char *fs_getcwd(char *pathname, size_t size);

/**
 * Parses the passed cwd into vector, uses stack to clean the pathname, and
 * then returns an allocated cleaned pathname.
 *
 * @warning Does not validate pathname's existence in the filesystem.
 *
 * @post Caller is expected to free the allocated pathname.
 *
 * @param char *pathname		the uncleaned, new cwd
 *
 * @param size_t size			the size of pathname
 *
 * @return char *pathname		the cleaned cwd
 */
char *fs_cleancwd(char *pathname, size_t size);

/**
 * Takes a pathname, cleans it, and grabs the last element of it.
 * This works exactly like `fs_cleancwd`, except it returns the last element
 * of the pathname. Does not check the filename's validity in the filesystem,
 * it is simply a helper function for cleaning filenames/directory names passed
 * into `fs_mv`. This was created because we need to put the filename in the
 * new DIRENT structure, but we were passing uncleaned names, i.e. "/dir". This
 * resulted in `DIRENT->filename` including the slashes, which is incorrect.
 *
 * @pre A valid char * is passed in.
 *
 * @post Caller is expected to free the resultant malloc'd string.
 *
 * @param char *pathname		The pathname to be cleaned of slashes.
 *
 * @param size_t size			The size of the pathname.
 *
 * @return the final element of the pathname without slashes.
 */
char *fs_getdirname(char *pathname, size_t size);

/**
 * Sets the current working directory to the given directory.
 * @param		char *pathname		the new current working directory
 * @return		int CODE			MFS_SUCCESS or ERR(CODE, MSG)
 */
int fs_setcwd(char *pathname);

/**
 * Checks if a path refers to a regular file.
 *
 * This function determines whether the specified path points to a regular file
 * by checking if it is not a directory.
 *
 * @pre filename may be NULL, in which case the function returns 0.
 *
 * @param char *filename         The path to check.
 *
 * @return int                   1 if the path refers to a regular file,
 *                               0 if it refers to a directory or does not
 * exist.
 */
int fs_isFile(char *filename);

/**
 * Checks if a path refers to a directory.
 *
 * This function determines whether the specified path points to a directory
 * by parsing the path and checking the directory attribute of the entry.
 *
 * @pre pathname may be NULL, in which case the function returns 0.
 *
 * @param char *pathname         The path to check.
 *
 * @return int                   1 if the path refers to a directory,
 *                               0 if it refers to a regular file or does not
 * exist.
 */
int fs_isDir(char *pathname);

/**
 * Deletes a file from the filesystem.
 *
 * This function removes a regular file (not a directory) from the filesystem,
 * releasing its allocated clusters and updating the parent directory.
 *
 * @pre filename must not be NULL and must refer to an existing file.
 * @pre The path must point to a regular file, not a directory.
 * @pre The file cannot be the root directory.
 *
 * @post The file is removed from the filesystem.
 * @post The parent directory is updated to mark the entry as unused.
 * @post The file's allocated clusters are released back to the filesystem.
 *
 * @param char *filename         The path to the file to be deleted.
 *
 * @return int                   MFS_SUCCESS on success,
 *                               MFS_FAILURE on error with message logged.
 */
int fs_delete(char *filename);

/**
 * Helper function for dir_append. Takes the parent directory vectory and it's
 * parent (AKA grandparent of the child in dir_append). Updates the copy of
 * parent inside grandparent. Writes it to disk if it is not ROOTFS or CWD
 * (they handle their own memory).
 *
 * @pre dir_append ensures the parameters are loaded into memory, correct, and
 * non-NULL.
 *
 * @param DIRENT *pdirvec		The parent of the child being appended in
 *                              dir_append().
 *
 * @param DIRENT gpdirent       The grandparent of the child being appended in
 *                              dir_append().
 *
 * @param const char *cname		The name of the child being appended (to search
 *                              for it in parent parent's directory vector).
 *
 * @return MFS_SUCCESS or MFS_FAILURE.
 */
int dir_update(DIRENT *pdirvec, DIRENT gpdirent);

/**
 * Takes a directory entry and appends it to the parent's directory vector.
 * @pre The parent must be a directory (to have a directory vector).
 *
 * @note cdirent filename is overwritten by name. If cdirent is a directory's
 * dot entry then we want that overwritten with its name in parent; if
 * cdirent is a file its name is expected to be the same in both case, and the
 * overwrite is a wasted operation to allow both a directory and a file to be
 * appended (that's OK).
 *
 * @note The child DIRENT created on the stack is what's assigned to the
 * parent's directory vector when appending (a shallow copy is OK here). The
 * caller is responsible for creating it how they like. This was done to allow
 * the same procedure to be reused for directories and files, and also to make
 * sure there's no clock scew on timestamps (likely nanoseconds, but that's
 * still an inconsistency).
 */
// XXX CHOOSE ONE
/**
 * Append a child directory to an existing directory vector.
 *
 * @param DIRENT *pdirvec		The parent directory vector.
 *
 * @param DIRENT cdirent		This child directory.
 *
 * @param const char *name		The name of the child directory to be
 * 								appended.
 *
 * @return the index of the pdirvec that the child dirvec was appended at, or
 * MFS_FAILURE on failure.
 *
 * @note ROOTFS and CWD changes are kept in memory and not immediately written
 * to disk. This is okay for ROOTFS, because it will write when we close the
 * filesystem. For CWD (if the CWD is not ROOTFS), changes should be written
 * when it's changed and when we close the filesystem.
 */
int dir_append(DIRENT **pdirvec, DIRENT cdirent, const char *name, int *valid);

/**
 * To be used when a directory is appended to a parent directory vector. The
 * parent directory vector now needs more memory; therefore, we provide
 * dir_mem_extend to supply that memory.
 *
 * @pre The directory vector to be extended must be loaded into memory already.
 * This function does not check it's the desired directory vector, so that
 * is up to the caller to ensure that before calling.
 *
 * @warning This function REASSIGNS the pointer if memory was extended.
 *
 * @param DIRENT **dirvec		The desired directory vector to extend in
 * 								memory.
 *
 * @param DWORD orig_size		The original memory size of the vector.
 *
 * @return MFS_SUCCESS on success or MFS_FAILURE on failure.
 */
int dir_mem_extend(DIRENT **dirvec, DWORD orig_size);

/**
 * Helper routine to increment all parent's child's DOT_DOT reclens. Iterates
 * through the parent directory, loads each entry (not . or .. as these are
 * handled elsewhere), updates it DOT_DOT reclen, then writes it back to disk.
 * This is expected to be called in fs_mkdir(), and always called there, as by
 * calling that function, we are officially appending a directory somewhere
 * (and thus the parent's reclen is 100% changing).
 *
 * @pre Caller is expected to pass in a loaded and valid pdirvec.
 *
 * @param DIRENT *pdirvec		The parent directory vector we just appended
 * 								a child onto with fs_mkdir().
 *
 * @return MFS_SUCCESS on success or MFS_FAILURE on failure.
 */
int reclen_increment(DIRENT *pdirvec);

/**
 * Helper routine to decrement all parent's child's DOT_DOT reclens. Iterates
 * through the parent directory, loads each entry (not . or .. as these are
 * handled elsewhere), updates it DOT_DOT reclen, then writes it back to disk.
 * This is expected to be called in fs_mkdir(), and always called there, as by
 * calling that function, we are officially appending a directory somewhere
 * (and thus the parent's reclen is 100% changing).
 *
 * @pre Caller is expected to pass in a loaded and valid pdirvec upon successful
 * child removal. This function does NOT validate that the reclen is changed
 * correctly (i.e., make sure the child is actually removed before calling
 * this function). All it does is decrement all other children's reclens,
 * so make sure this is the desired affect!
 *
 * @param DIRENT *pdirvec		The parent directory vector we just removed
 * 								a child from with fs_rmdir().
 *
 * @return MFS_SUCCESS on success or MFS_FAILURE on failure.
 */
int reclen_decrement(DIRENT *pdirvec);

/**
 * @struct fs_stat
 * This is the strucutre that is filled in from a call to fs_stat
 *
 * @var off_t st_size			Total size, in bytes.
 * @var blksize_t st_blksize	Block size for filesystem I/O.
 * @var blkcnt_t st_accesstime	Number of 512B blocks allocated.
 * @var time_t st_accesstime	Time of last access.
 * @var st_modtime				Time of last modification.
 * @var st_createtime			Time of last status change.
 */
struct fs_stat {
	off_t st_size;
	blksize_t st_blksize;
	blkcnt_t st_blocks;
	time_t st_accesstime;
	time_t st_modtime;
	time_t st_createtime;
};

/**
 * Gets file or directory statistics.
 *
 * Retrieves various attributes and information about a file or directory
 * specified by the given path and fills the provided fs_stat structure.
 *
 * @param const char *path   Path to the file or directory to get information
 * about.
 * @param struct fs_stat *buf Pointer to a fs_stat structure to be filled with
 *                           file information including size, block size, access
 *                           times, etc.
 *
 * @pre path must be a valid path string.
 * @pre buf must be a valid, allocated fs_stat structure.
 *
 * @post buf is filled with information about the file or directory if found.
 * @post Any allocated memory for path_info is freed before returning.
 *
 * @return int              MFS_SUCCESS on success, MFS_FAILURE if the path
 *                          wasn't found or other error occurred.
 */
int fs_stat(const char *path, struct fs_stat *buf);

/**
 * "touches" a file, but doesn't allocated space for it. Appends the directory
 * entry of the file to the parent's directory vector.
 *
 * @pre A valid path_info already checked by PARSE_PATH_CHECK and checked to
 * make sure a file with this name can be created in parent.
 *
 * @post The file's directory entry is appended to the parent's directory
 * vector, including any resizing that needs to be done. It's filesize and
 * start_cluster will be INVALID_WORD to be assigned later by an allocation
 * routine.
 *
 * @param PathInfo *path_info	PathInfo containing a pointer to the parent's
 * directory and the name of this file; index should be only valid to caller.
 *
 * @return The return code of dir_append. That's the failure point to this
 * procedure. Refer to dir_append for how to handle it's error code.
 */
int fh_touch(PathInfo *path_info);

/**
 * In the case that we receive an O_TRUNC flag, we need to free all the previous
 * disk allocations of the file handle and reset the file to an uninitialized
 * state. As open(3) says, "If the file already exists and is a regular file and
 * the  access  mode  allows  writing  (i.e.,  is  O_RDWR  or O_WRONLY) it will
 * be truncated to length 0." Thus, for our filesystem, we effectively set the
 * file handle's state to as if it were touched but not created. This function
 * performs the specialized task of doing only that. The actual confirmation
 * that a O_TRUNC flag has been received is handled higher up the call stack.
 * Upon receipt, our API then calls this function to perform the operation on
 * the file handle.
 */
int fh_trunc(DIRENT *de);

/**
 * Creates (allocates disk space) for an already existing file.
 *
 * @pre File must be "touched" by fh_touch first. We do not know immediately if
 * a file should have data, so we separate (1) the directory entry procedure and
 * (2) the disk allocation procedure into two separate procedures. The directory
 * entry's start cluster and size is expected to be INVALID_WORD and
 * INVALID_DWORD, respectively; although we'll overwrite those here so be
 * careful of avoiding disk corruption if those are already set.
 * XXX we just error check those, so we should rewrite that we error check
 * (probably as a post).
 *
 * @post The file's directory entry will have a valid start cluster and
 * filesize, and is ready to write to.
 *
 * @param DIRENT *dirent	A pointer to the file's directory entry that will be
 * modified. MUST be a pointer (i.e., address) and not a struct, as this memory
 * needs to be modified.
 *
 * @param ull_t size		The size (in bytes) of disk space to allocate to
 * this file. MUST fit in `MAX_DWORD - 1` as that is the largest filesize we
 * support.
 *
 * @return MFS_SUCCESS on success; MFS_FAILURE and the failure printed to log on
 * failure.
 */
int fh_create(DIRENT *dirent, ull_t size);

/**
 * Getter routine for pathInfo. Uses parse_path to validate file's exitence, and
 * if successful, populates a pathInfo structure with the necessary information.
 * If the file was not found, it errors out unless O_CREAT was specified. This
 * is particularly used in b_io, where it touches the file if O_CREAT was
 * passed.
 *
 * @param const char *fname		The file that you want a pathInfo for.
 *
 * @param int flags				How we can later use the file (i.e., O_RDONLY).
 *
 * @return fileInfo				The respective pathInfo for the caller specified
 * 								file.
 */
PathInfo *fh_path_info(const char *fname, int flags);

/**
 * To be called when a directory is resized to (1) check if it needs to be
 * extended on disk and (2) extend it on disk if needed. We use dir_extend as a
 * conditional check for success when we dir_append to handle the respective
 * resizing on disk. This function is effectively a wrapper for free_grow that
 * does some preprocessing, then extracts the neccessary information from the
 * directory's dot entry and passes it to free_grow to perform the grow
 * operation (or not). free_grow is responsible for its own error logging - we
 * simply return success whether the filesystem was grown or not. We do return
 * failure on our own error conditions though, and log the error.
 *
 * @pre dirvec must not be NULL and must be a valid directory. Expected filesize
 * must be updated elsewhere; this function confirms that the directory's
 * filesize matches that allocated on disk and extends if neeeded.
 *
 * @post If extended, FAT chain is extended; if not extended, no postcondition
 * to the FAT. The caller is responsible for writing data to the extended
 * space.
 *
 * @param DIRENT *dirvec		Pointer to the directory vector that was just
 * 								appended to.
 *
 * @return MFS_SUCCESS on success (whether extended or not), MFS_FAILURE on
 * error with the appropriate message logged.
 */
int dir_extend(DIRENT **dirvec, DWORD size);

/**
 * This function is to be called when a directory vector is full of DIR_UNUSED
 * entries. It trims away excess DIR_UNUSED by calculating it's current
 * filesize, how many directories there are used, unused, and DIR_TERMINATE.
 * It shrinks the clusters down to the minimal amount required, and then
 * writes the data back onto disk.
 *
 * @pre A pointer to a director vector that's already loaded into memory.
 *
 * @param DIRENT *dirvec		The desired directory vector that needs
 * 								trimming.
 *
 * @param DIRENT pde			XXX
 */
int dir_trim(DIRENT *dirvec, DIRENT pde);

#endif
