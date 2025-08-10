# Building a POSIX-Compliant FAT-Based Filesystem From Scratch
## Types
Before starting, let's define some domain-specific types and macros that we'll
use consistently throughout our filesystem. Defining the types here will
provide us some ergonomicness to change our implementation details at a later
point (e.g., to support a larger filesystem, or a different ABI, etc.). As long
as we stay within our well-defined API, we can change our types in one place and
extend our filesystem for aforementioned use-cases dynamically. Primarily
though, we want to support a relative small and simple filesystem until we get
things working, so we can have easy debugging and filesystem inspection before
scaling to a larger size.  
  
We'll be heavily inspired by Microsoft(R)'s FAT and types in our initial types.
Notably, we're going to keep our words as 16 bits (2 bytes), even though a word
on amd64 is 64 bits. We're going to stay unsigned to utilize the full range of
our bits. We'll also define some max and sentinel values since we won't be using
<0 for sentinel values.  
  
```C
// types.h
// Byte API:
typedef unsigned char BYTE;
typedef uint16_t WORD;
typedef uint32_t DWORD;

#define INVALID_BYTE 0xff
#define INVALID_WORD 0xffff
#define INVALID_DWORD 0xffffffff

#define MAX_BYTE 0xff
#define MAX_WORD 0xffff
#define MAX_DWORD 0xffffffff
```
  
We use the better-defined `uintX_t` instead of things like `unsigned char`,
because we want to avoid ambiguity in the C ABI. We'd also like our filesystem
to be portable across different architectures.


--------------------------------------------------------------------------------
## Volume Control Block (VCB)
The first task of designing our filesystem is to design our volume control block (VCB),
which will serve as either
(1) the entry and lookup point for an existing volume of our filesystem or (2)
the initialization bootstrap of our filesystem.  
  
We'll design our VCB as follows:
 * `BYTE init` - We have a initialized byte to keep track of whether this VCB
   has been previously initialized or not. We have this as the first byte in the
   VCB with a unique identifier, so we can easily check at our portions of our
   initialization code (e.g., FAT and ROOTFS) on whether we should read into
   memory from disk or allocate new.
 * `BYTE oem[OEM_SIZE]` - We have an OEM specification for who created this
   version of our filesystem. In our case it reads "MYFS1" for "My Filesystem
   Version 1", although we allow different versions of our filesystem.
 * `WORD bytes_per_sector` - We keep track of how many bytes per sector/bytes
   per block for how our filesystem was initialized.
 * `WORD reserved_sectors` - Reserved sectors are anything before root start.
   Our initial design includes the VCB in the FAT, but this allows migration to
   a more opaque filesystem where the FAT only knows data (and avoids client
   access of reserved sectors).
 * `BYTE fatnum` - This byte holds the number of FATs we have. We allow copies
   of the FAT in case the primary copy is unreadable.
 * `WORD rootdirs` - The initial number of directories that are allowed in root.
   We allow a non-contiguous resize of root, but we initially allocate a
   contiguous root. This value governs that.
 * `WORD sectors_per_fat` - The size the FAT occupies on disk.
 * `WORD total_clusters` - Our FAT allows upscaling a one-to-one block to
   cluster mapping for increased filesystem size. In our assignment
   specification this always resolves to one-to-one. To support an increased
   size, however, a cluster can be multiple blocks.
 * `DWORD hidden` - The amount of sectors before our partition; for zero-based
   logical block addressing, in case our starting physical address is not at
   zero.
 * `uint64_t signature` - Our unique signature. When we first initialize, we
   check whether our signature is already initialized or not. If yes, then we
   load the existing filesystem; if no, then we initialize a new filesystem.
 * `DWORD id` - Our volume ID (for multiple volumes).
 * `BYTE label[LABEL_SIZE]` - This partition's label. In the simple case,
   "MYFS0" as this is `MYFS` partition zero.
 * `BYTE sysid[SYSID_SIZE]` - The system ID. Generically we assign as "NA",
   though we put this here for different Linux distribution tagging.

With the following macros:
```C
// types.h
// VCB constants:
#define LABEL_SIZE 10
#define SYSID_SIZE 8
#define BOOTCODE_SIZE 448
#define OEM_SIZE 8
#define ROOTDIRS 32
```


--------------------------------------------------------------------------------
## Directory Entry (DE)
The second major design point we need to consider if our directory entry. We're
really wanting our filesystem byte size to be in powers of two, so we can easily
inspect the state of filesystem in a hexdump and confirm correctness.  
  
We use a FAT16 inspired directory entry, however with some adjustments. Our
directory entry is exactly 64 bytes. We do this for power of two offsets on
disk. We can have well-defined allocation units, allowing effective usage of
available sector size. There's a couple limitations to that design, however:
 * Our maximum file name size is 43 bytes.
 * The trade-off of well-defined allocation units comes at the cost of future
   extensibility.
 * We must bit-pack our time. POSIX `time_t` is not well-defined across platforms
   (can be 32 bits or 64 bits). Although our ABI is stable due to the Ubuntu VM,
   that's one single target ABI. We would like to support multiple ABIs. Thus,
   we convert `time_t` to a packed 16 bits, to have a stable ABI.

Thus our filesystem's directory entries contain:
 * `BYTE filename[FILENAME_SIZE]` - A 43 byte file name.
 * `BYTE attr` - An attribute byte for whether this is a directory or a file,
   and different POSIX open flags.
 * `WORD ctime, WORD cdate, WORD atime, WORD adate, WORD wtime, WORD wdate` -
   Creation, access, and last write time/date.
 * `WORD start_cluster` - The start cluster in the FAT.
 * `WORD parent_cluster` - The parent directory's cluster.
 * `DWORD filesize` - The file size (0 if a directory).

Our final directory entry struct:
```C
typedef struct DIRENT {
	BYTE filename[FILENAME_SIZE];	// 128 bytes
	DWORD mode;						// 4 bytes
	DWORD uid;						// 4 bytes
	DWORD gid;						// 4 bytes
	DWORD flags;					// 4 bytes
	BYTE attr;					 	// 1 byte
	WORD ctime;					  	// 2 bytes
	WORD cdate;					  	// 2 bytes
	WORD atime;					  	// 2 bytes
	WORD adate;					  	// 2 bytes
	WORD wtime;					  	// 2 bytes
	WORD wdate;					  	// 2 bytes
	WORD start_cluster;			  	// 2 bytes
	WORD reclen;				  	// 2 bytes
	DWORD filesize;				  	// 4 bytes
} __attribute__((packed)) DIRENT;
```


### Discussion


#### Padding and calloc(3)
We still pad, but with NULL-terminators. We can calloc the
filename when we allocate in memory, and then when we write it to disk it will
still be padded. That saves a mistake-prone padding procedure.  

### Implementation
#### filesize vs. reclen
Initially we made the assumption that since a directory doesn't have a
"filesize" we could use the filesize in our `DIRENT` struct to record the
directory entry's record length (reclen). However, at a later point we found in
traversing our FAT that we do indeed need to know the entire size of the buffer
of a directory entry. This is because we'll `traverse_fat` and fill that buffer
with the entire directory as it's represented on disk. This size is different
from the size of the directory as a record length (i.e., how many directory
entries are in this directory). Thus, we need to know both the record length
(virtually size of the directory) and the filesize (physical size of the
directory on disk) as two different entities.
 1. The `reclen` for knowing the size of this directory vector.
 2. The `filesize` for knowing how large a buffer to allocate to read from the
    FAT.


--------------------------------------------------------------------------------
## File Allocation Table (FAT)
### Sectors Per Cluster
If we calculate our sectors per cluster cleverly then we always know our FAT
table will be filled. We can also scale up to avoid jumping and reading blocks
all over the place. We implemented a wrapper function to handle this
calculation, so there's ergonomicness in our FAT table. Also, we added macros
`MAX_CLUSTERS` and `MAX_CLUSTER_SIZE` to keep track of our FAT table size. We scale
up the sectors per cluster as much as much. However, we're simply resolving this
to one now to avoid the need for clusters (e.g., large filesystem); though we
keep the design to allow scaling.


### Traversing the FAT: `traverse_fat`
Traversing the FAT is a very common task that needs to be done. Essentially the
flow will always be:
 * Be at a starting cluster.
 * Traverse to ending cluster of this entry in the FAT.
 * Perform some operation on each cluster.

To facilitate this operation we designed a next iterator to traverse from a
starting cluster to its end cluster, and a for each callback that takes a
function pointer and data to apply to each cluster. We designed a Context
structure that stores the VCB and the current cluster, and has a void *data for
whatever data needs to be applied during the callback. It's then the job of each
function pointer to handle it's data appropriately. By abstracting into a
callback, we can uniform the access of the FAT and give higher-level functions
an API to perform per cluster. The higher-level functions are then responsible
to know what to do with their data; they extract the VCB pointer, the current
cluster, and cast the data to their expected operation data. This design gives
us an easy way to perform complex operations without getting mucked in the
implementation details of the FAT; it also makes it so implementation details
only have to change in one place, if all our higher-level design is simply using
the provided callback. Additionally, higher-level functions can apply operations
per cluster and not necessarily need to know about the larger structure of the
FAT, which greatly simplifies their operations.        
  
With the callback, we can easily
 * Print data at each cluster.
 * Traverse from the starting cluster of a file to the ending cluster.
 * Find all directory entries in a directory if they span multiple clusters.
 * Start from root and find the total disk space allocated.
   * **Note:** FAT does not use a freespace bitmap - to find the freespace read the
    entire FAT and count how many clusters are used.
 * Other useful things.

`traverse_fat` - takes a starting cluster and a function pointer to a callback.
It traverses from that starting cluster to the ending cluster
(e.g., `#define EOF 0xfff8`), and applies a callback at each cluster. Many
complicated operations can be applied via the callback (e.g., printing for
debugging, reading files, scanning for directories, etc.), while the underlying
traversal is abstracted. That, of course, also requires a `Context`. We a have a
`Context` with a starting cluster and `void *data` for the callback operation’s data.  


#### Discussion

#### Implementation
##### Writing Correctly From Our FAT
We were having the following segmentation fault (`heap-buffer-overflow`):
```
[DEBUG] api.c:78: traverse_fat: cluster: 89
[DEBUG] freespace.c:50: write_data_helper: ctx->data DUMP:
0000u: =================================================================
==43==ERROR: AddressSanitizer: heap-buffer-overflow on address 0x515000001b80 at pc 0x5578caf90667 bp 0x7ffe6c52d4e0 sp 0x7ffe6c52d4d0
READ of size 1 at 0x515000001b80 thread T0
    #0 0x5578caf90666 in write_data_helper /home/fs/app/freespace.c:50
```
This is because of in the case of `END_OF_FILE` we still try to access the
memory anyway, even though there's no memory there (the FAT is at
`END_OF_FILE`). We need to prevent our callback from being applied in that case.  
  
If we looked at our call:
```C
while (ctx->cluster != FREE_CLUSTER && ctx->cluster != BAD_SECTOR &&
	   ctx->cluster != END_OF_FILE) {
	DPRINT("cluster: %d", ctx->cluster);

	int ret;
	if ((ret = f(ctx)), ret != MFS_SUCCESS) { // callback
		return ret;
	}

	ctx->cluster = next_cluster(ctx->cluster);
}
```
We see the exact cause of this. Instead of indexing the FAT, we're referring to
the cluster directly. Our stop condition is thus potentially off-by-one in the
FAT. For example:
```
ctx->cluster: 0
fat[0]: END_OF_FILE
ctx->cluster: 1: END_OF_FILE
```
We should index the FAT instead of looking at the cluster directly, because it's
possible `cluster - 1` is `END_OF_FILE` in the FAT, but cluster isn't
`END_OF_FILE` until one iteration later.  
  
This is illustrated mostly clearly in our patch:
```C
WORD cluster = ctx->cluster;
while (fat[cluster] != FREE_CLUSTER && fat[cluster] != BAD_SECTOR &&
	   fat[cluster] != END_OF_FILE) {
	DPRINT("cluster: %d", cluster);
	DPRINT("value: %d", fat[cluster]);

	int ret;
	if ((ret = f(ctx)), ret != MFS_SUCCESS) { // callback
		return ret;
	}

	ctx->cluster = next_cluster(cluster);
}
```
Notice how we're now indexing the FAT with the cluster instead of looking at the
cluster directly. This is the intended implementation. The cluster
the FAT points to can be `END_OF_FILE` (which would be the next cluster), but we
wouldn't find that out until one past `END_OF_FILE` if we look at the cluster
directly (we'd be at the next cluster to find that out, and over-indexing). We 
should look at the index of the cluster into the FAT, NOT the cluster directly -
the cluster directly will be off-by-one because it's the next of its index into
the FAT.


### Logical Block Addressing (LBA) - Low-Level
First task with the FAT mkdir skeleton was to port into the existing mfs
interface. From there, the unknowns (e.g., clusters and file size) could be more
fleshed out and interplay with the LBA interface. Noticing that
startPartitionSystem() needs to be called first, we put that skeleton with a
switch statement on the return value to start fleshing out.  
  
The first task was to calculate the filesystem size after volume size and block
size had been populated. Recall the formula: `blocks = (bytes + block_size - 1) / block_size`.
We're given block size and volume size is the amount of bytes the caller is
requesting.


### Calculations
The calculations for FAT are simple and well-documented (as cited by external
sources). However, they rely on the VCB's initialization before calculating, and
are thus dynamic. Initially, all the needed calculations were simply stored in a
function, where no clear way to access them - based on the dynamic nature, they
couldn't simply be constants. The problem with that, is it's hard for an
individual value to leave that function, and creating many functions seemed "cluttered".
The ultimate (and ideal) solution is to simply provide the VCB as a parameter to
macros and inline each calculation with its respective macro. These macros were
to be placed in `fat_macros.h`. The need for this really came to fruition when
trying to initialize the root partition (and many times before that). Many
calculations from the VCB were needed to initialize the root partition. With the
macro solution, this is trivial and well-integrated.  
  
Before the macros:
```C
// get the location of the rootfs: vcb -> FAT -> rootfs
int vcbloc = VOLUME_START;
int fatloc = VOLUME_START + vcb->reserved_sectors;
int rootloc = fatloc + (vcb->fatnum * vcb->sectors_per_fat);
```
After the macros:
```C
// get the location of the rootfs: vcb -> FAT -> rootfs
int block = ROOT_START(vcb);
```


### Globals
Let’s change all the function signatures to not have `vcb*`, `rootfs*`, `fat*`.
Let’s global the FAT for now. Not sure if that’s the end solution, but seems 
sensible with the `VCB` and `ROOTFS` global. Change the functions that return the
current pointers to return an int - success or failure. The second part of that
is in that functions that had `NULL` in the syslog macros, will need to return
`MFS_FAILURE`. That completes the global integration.


### Discussion
In the FAT, each cluster is an index into the FAT, with its value either being
the next cluster in the chain or one of the following:
 * `#define FREE_CLUSTER 0x0000` - This is going to be changed to a sentinel
   value aside from zero, so we know when the FAT ends. We can also assign
   contiguous clusters easier (i.e., we have all these free clusters in a
   row...)
 * `#define BAD_SECTOR 0xfff7`
 * `#define EOF 0xfff8`

From there, we essentially keep looking up the next cluster until we reach one
of the above reserved values.  

For the directory entries, they store the cluster that they’re at in the FAT.
Thus, when you find the filename you’re looking for, you’ve found the cluster.
You then index the FAT and follow the chain. In the file condition, the end of the
chain is EOF and each cluster contains the data along the way. In the directory condition,
it’s simply a list of more directory entries on disk. That can potentially span multiple clusters,
so in that case they’ll need to be traversed. The end of the directory entry list
is marked by the last directory having 0 as the first byte (e.g. filename[0] == 0).
For subdirectories you then jump to the next cluster. How do we know where we came from?
We can put a parent cluster into our FAT directory entry.


### Issues and Resolutions
#### Global FAT Pointer: `load_directory`
After debugging a NULL failure down the callstack to `load_directory`, we
finally found the source of failure:
```
Apr 19 16:47:39 gentoo fsshell: Attempted read from free cluster.
```
If we add some `DPRINT` and `DDUMP` statements around that error, we see:
```
[DEBUG] path.c:78: load_directory: dir_entry DUMP:
0000: 66 6f 6f 00 00 00 00 00  00 00 00 00 00 00 00 00 
0016: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0032: 00 00 00 00 00 00 00 00  00 00 00 00 00 04 0a bf 
0048: 93 5a 0a bf 93 5a 0a bf  93 5a 00 00 02 00 00 00 

[DEBUG] path.c:89: load_directory: start_cluster: 0
[DEBUG] path.c:90: load_directory: read_cluster failed
```
Our `start_cluster` is in the last 8 bytes; our memory layout of the last 8
bytes is:
```
wdate (2 bytes) | start_cluster (2 bytes)   | filesize (4 bytes)
```
And if we inspect the last 8 bytes:
```
93 5a 00 00 02 00 00 00
```
We see cluster in indeed zero.  
  
We don't find any calls to `mkdirent` that set it to zero. We see that
`createdir` sets `mkdirent`'s start_cluster to a `Context` struct that's pass to
`createdir`. We don't have very many areas where we instantiate these bits of
code, so we'll systematically `DPRINT` their values at each point to ascertain
the root cause. We find that `Context` does get assigned to zero at some point
by grepping for it in our debug:
```
$ ./run.sh -c | grep ctx.cluster
[DEBUG] mfs.c:168: fs_mkdir: ctx.cluster: 88
[DEBUG] mfs.c:168: fs_mkdir: ctx.cluster: 0
```
Expanding the grep:
```
$ ./run.sh -c | grep -A 10 -B 10 "ctx.cluster: 0"
[DEBUG] path.c:49: find_in_directory: Current filename: ..
[DEBUG] path.c:63: find_in_directory: Filename not found: foo
[DEBUG] path.c:154: parse_path: idx: -2
[DEBUG] path.c:157: parse_path: Found last component of path: foo
[DEBUG] mfs.c:136: fs_mkdir: PARSE_PATH_CHECK exited
[DEBUG] mfs.c:138: fs_mkdir: PathInfo check entered
[DEBUG] mfs.c:148: fs_mkdir: PathInfo check exited
[DEBUG] mfs.c:152: fs_mkdir: last_element: foo
[DEBUG] mfs.c:156: fs_mkdir: Directory vector size: 4096
[DEBUG] mfs.c:162: fs_mkdir: Chunk size: 4096
[DEBUG] mfs.c:168: fs_mkdir: ctx.cluster: 0
[DEBUG] mfs.c:174: fs_mkdir: DIRENT_PER_CLUSTER: 8
[DEBUG] mfs.c:182: fs_mkdir: cdirvec reclen: 3
[DEBUG] mfs.c:183: fs_mkdir: cdirvec size: 192
[DEBUG] mfs.c:184: fs_mkdir: cdirvec dot: .
[DEBUG] mfs.c:185: fs_mkdir: cdirvec dot dot: ..
[DEBUG] mfs.c:188: fs_mkdir: chunk->size: 4096
[DEBUG] freespace.c:150: free_commit: Entered
[DEBUG] freespace.c:162: free_commit: Passed error
[DEBUG] freespace.c:166: free_commit: size: 8
[DEBUG] freespace.c:179: free_commit: size: 8
```
We establish a control flow of what's causing this, and inspect our clusters
that freespace allocated:
```C
#ifdef DEBUG
DPRINT("Chunk size: %d", chunk->size);

DPRINT("Inspect clusters: Begin");
int clusters_size = chunk->size / CLUSTER_SIZE(vcb);
for (int i = 0; i < clusters_size; i++) {
	DPRINT("clusters[%d]: %d", i, chunk->clusters[i]);
}
DPRINT("Inspect clusters: End");
#endif
```
*Note:* We have to wrapper this loop in a `ifdef DEBUG` guard even though
`DPRINT` already accounts for that, because we want to preprocess out the loop
without `DEBUG` off.  
  
And we see that our freespace allocator is incorrectly offering clusters:
```
[DEBUG] mfs.c:165: fs_mkdir: Inspect clusters: Begin
[DEBUG] mfs.c:168: fs_mkdir: clusters[0]: 0
[DEBUG] mfs.c:168: fs_mkdir: clusters[1]: 1
[DEBUG] mfs.c:168: fs_mkdir: clusters[2]: 2
[DEBUG] mfs.c:168: fs_mkdir: clusters[3]: 3
[DEBUG] mfs.c:168: fs_mkdir: clusters[4]: 4
[DEBUG] mfs.c:168: fs_mkdir: clusters[5]: 5
[DEBUG] mfs.c:168: fs_mkdir: clusters[6]: 6
[DEBUG] mfs.c:168: fs_mkdir: clusters[7]: 7
[DEBUG] mfs.c:170: fs_mkdir: Inspect clusters: End
```
Those clusters should already be taken by VCB, FAT, and ROOTFS.  
  
If we debug `free_next` for finding the next free clusters in our FAT, we see:
```
[DEBUG] freespace.c:246: free_next: FREE_CLUSTER: 0
[DEBUG] freespace.c:246: free_next: FREE_CLUSTER: 1
[DEBUG] freespace.c:246: free_next: FREE_CLUSTER: 2
[DEBUG] freespace.c:246: free_next: FREE_CLUSTER: 3
[DEBUG] freespace.c:246: free_next: FREE_CLUSTER: 4
[DEBUG] freespace.c:246: free_next: FREE_CLUSTER: 5
[DEBUG] freespace.c:246: free_next: FREE_CLUSTER: 6
[DEBUG] freespace.c:246: free_next: FREE_CLUSTER: 7
```
This is also after we just successfully allocated free_space on an earlier call.
This is a tricky problem. Let's memory dump part of our FAT right before this call to inspect the state of
our FAT at this call.  
  
On our earlier (successful) call, our FAT looks as follows in memory:
```
[DEBUG] freespace.c:248: free_next: FREE_CLUSTER: 95
[DEBUG] freespace.c:45: find_clusters: fat DUMP:
0000: f8 ff 02 00 03 00 04 00  05 00 06 00 07 00 08 00 
0016: 09 00 0a 00 0b 00 0c 00  0d 00 0e 00 0f 00 10 00 
0032: 11 00 12 00 13 00 14 00  15 00 16 00 17 00 18 00 
0048: 19 00 1a 00 1b 00 1c 00  1d 00 1e 00 1f 00 20 00 
0064: 21 00 22 00 23 00 24 00  25 00 26 00 27 00 28 00 
0080: 29 00 f8 ff 2b 00 2c 00  2d 00 2e 00 2f 00 30 00 
0096: 31 00 32 00 33 00 34 00  35 00 36 00 37 00 38 00 
0112: 39 00 3a 00 3b 00 3c 00  3d 00 3e 00 3f 00 40 00 
0128: 41 00 42 00 43 00 44 00  45 00 46 00 47 00 48 00 
0144: 49 00 4a 00 4b 00 4c 00  4d 00 4e 00 4f 00 50 00 
0160: 51 00 52 00 f8 ff 54 00  55 00 56 00 57 00 f8 ff 
0176: f6 ff f6 ff f6 ff f6 ff  f6 ff f6 ff f6 ff f6 ff 
0192: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
```
That's how we expect it to look.  
  
On our failure call:
```
[DEBUG] freespace.c:248: free_next: FREE_CLUSTER: 0
[DEBUG] freespace.c:248: free_next: FREE_CLUSTER: 1
[DEBUG] freespace.c:248: free_next: FREE_CLUSTER: 2
[DEBUG] freespace.c:248: free_next: FREE_CLUSTER: 3
[DEBUG] freespace.c:248: free_next: FREE_CLUSTER: 4
[DEBUG] freespace.c:248: free_next: FREE_CLUSTER: 5
[DEBUG] freespace.c:248: free_next: FREE_CLUSTER: 6
[DEBUG] freespace.c:248: free_next: FREE_CLUSTER: 7
[DEBUG] freespace.c:45: find_clusters: fat DUMP:
0000: f6 ff f6 ff f6 ff f6 ff  f6 ff f6 ff f6 ff f6 ff 
0016: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
```
What a strange bug. It seems like we've lost our FAT and then rewrite to a new
FAT.  
  
First, let's make sure we aren't losing (or reassigning) our global FAT pointer
throughout multiple translation units. We'll use
`DPRINT("fat pointer: %p", (void*)fat);` to confirm that at multiple points in
our program. We'll `grep "fat pointer:"` and make sure it's consistently the
same in every part we test.  
  
We find:
```
[DEBUG] fat.c:43: init_fat: fat pointer: 0x52a000000200
[DEBUG] freespace.c:74: find_clusters: fat pointer: 0x52a000000200
[DEBUG] freespace.c:74: find_clusters: fat pointer: 0x52a000006200
```
We are indeed losing our FAT pointer. Now that we've found the issue, we can
work on addressing it.  
  
After grepping the entire codebase for every instance of the fat pointer (and
systematically looking at each instance), we found ONE other location where FAT
is allocated:
```C
// XXX PROBLEMATIC REASSIGN OF GLOBAL FAT POINTER
int read_fat(void) {
#ifndef FAT_POINTER_BUG
	int block = FAT_START(vcb);

	if (fat != NULL) {
		free(fat);
	}

	int alloc = vcb->sectors_per_fat * vcb->bytes_per_sector;
	fat = malloc(alloc);    // XXX DOUBLE ALLOCATION OF FAT HERE
	if (fat == NULL) {
		ERR(MFS_FAILURE, "malloc failed.");
	}

	if (LBAread(fat, vcb->sectors_per_fat, block) != vcb->sectors_per_fat) {
		free(fat);
		fat = NULL;
		ERR(MFS_FAILURE, "FAT read failure");
	}

	return MFS_SUCCESS;
#else
	return MFS_SUCCESS;
#endif
```
We applied the above preprocessor manipulations and tested again:
```
[DEBUG] fat.c:43: init_fat: fat pointer: 0x52a000000200
[DEBUG] freespace.c:74: find_clusters: fat pointer: 0x52a000000200
```
Of course, we immediately segmentation faulted from the function that relied on
`read_fat`, but we've found the double-allocation and can solve from there. What
a nightmare! One must be *extremely careful* with globals not to reallocate.


### Implementation
 * Changed generic `calloc(2)` to `malloc(2)` with `memset(2)` and
 `FREE_CLUSTER`. The reason for this is to bind everything to our API; if we
 change `FREE_CLUSTER`'s value because of better implementation details, then we
 only change the macro because our API is upheld in all places. We debated
 changing our `FREE_CLUSTER` implementation, which triggered this change -
 although we haven't (yet).


#### Handling `END_OF_FILE`
Upon debugging, we noticed this interesting snippet:
```
[DEBUG] api.c:80: traverse_fat: cluster: 90
[DEBUG] api.c:81: traverse_fat: value: 65526
[DEBUG] api.c:150: write_cluster: lba_pos: 90
[DEBUG] api.c:153: write_cluster: lba_count: 1
[DEBUG] api.c:80: traverse_fat: cluster: 90
[DEBUG] api.c:81: traverse_fat: value: 65526
[DEBUG] api.c:150: write_cluster: lba_pos: 65526
[DEBUG] api.c:153: write_cluster: lba_count: 1
```
Notice how `lba_pos` is 65528, or `END_OF_FILE`. We're attempting to write at
the `END_OF_FILE` index with LBA. That is NOT expected behaviour.  
  
We writing cluster 90 as expected, but we continue forward to `END_OF_FILE` and
try to write that too!  

##### Solution
There was an error with our `traverse_fat` routine (which we tracked down
through this debugging callstack). We had `and` operators instead of `or` operator
for our condition to break out of traversal loop. None of those conditions can
be met simultaneously and it should be `or`. After correcting the logic, our
`traverse_fat` works as expected.  
  
That was the solution, but happened to break on another case! The true reason is
that we were forgetting to check against `RESERVED_CLUSTER` because it was a
new condition. After finding that we could fix the `traversal_fat` loop to be
`and` operators again (since after all, discrete math's logical negations held
our logic to be true whether we put the inverse or the positive at the end or
the beginning).


--------------------------------------------------------------------------------
## rootfs
We need to design our root filesystem. This is the root of our filesystem tree
and the source of truth for traversing the rest of our filesystem. We'll always
have rootfs in memory to refer back to at all points our filesystem is mounted.  
 
### Writing ROOTFS
We went back and forth on the best way to handle writing `ROOTFS`.
 1. Immediately write it when it's initialized, while still keeping a copy in
    memory
     * Con: We can easily become out of sync, because we have two states.
 2. Keep `ROOTFS` in memory the entire time and write at the very end.
     * Pro: We're never out of sync.
     * Con: If our filesystem has a fatal error during execution then it's
       possible for rootfs to never be written. This has a snowball effect of
       corrupting the entire filesystem, because we'll have written data to disk
       with the assumption of rootfs' state in memory. If that state isn't
       correctly written to disk, then our filesystem can be difficult to
       reverse-engineer back to an uncorrupted state.

We choose to keep `ROOTFS` in memory until we exit the filesystem, then write.
Since `ROOTFS` is always held in memory it doesn't matter when we write it and
this keeps one state to keep track of (setting aside the fatal exit scenario). A
fatal exit corrupts much more than `ROOTFS` (maybe `FAT` and `VCB` too,
depending on when it occurs), so we can assume that's a worst-case scenario that
impacts much more than `ROOTFS`. Of course, we should handle that scenario
correctly and have a graceful fatal exit with these implications in mind. Either
way, keeping `ROOTFS` in memory is a safe assumption that we can plan around and
avoids maintaining two states.  
  
To plan around this, we also added a `ROOTFS` allocation preemptively in
`init_fat`. We want to allocate `ROOTFS` at the start of the disk immediately so
our freespace allocator can take over after and not accidentally allocate
freespace at the start of disk that was supposed to go to `ROOTFS`.  
  
We also need a well-defined start point for `ROOTFS`. So that it's start
location can be found at different points in execution, without our freespace
allocator. We defined a macro `ROOT_CLUSTER(vcb)` that calculates the expected
start point of `ROOTFS` from the VCB (our initial VCB initialize can change the
state of our filesystem, but once it's been decided it's static).  
  
Finally, we still use our freespace allocator, since that interface has been
unit tested to be correct when managing freespace, but with a slight caveat:
Instead of letting freespace provide `ROOTFS` a `Chunk`, `ROOTFS` creates its
own `Chunk` since it knows how large it is and where it's stored in the FAT.
`ROOTFS` then sends that `Chunk` to `free_commit` and freespace commits it as if
it was a normal `Chunk` that freespace allocated.

#### When to Write `ROOTFS`
```C
// We have two options at this point:
// 	(1) We can hold ROOTFS in memory and write at the very end (this might
// 	cause things to be written BEFORE ROOTFS).
// 	(2) We can write ROOTFS now, and then write it again when we exit (if
// 	there's any changes).
```

##### Solution
Hold `ROOTFS` until the very end and preemptively allocate space in the FAT in
`init_fat`. Then create `ROOTFS`'s own `Chunk` outside of `free_alloc` and use
`free_commit` to write the `Chunk` with our freespace allocation, but with the
space reserved ahead of time in the FAT.  
  

```
C
// XXX Until we decide if we use our freespace allocator for ROOTFS.
// #define ROOTFS_MEM
```

##### Solution
We can remove our preprocessor manipulations and stick to an API (see above).



### Issues and Resolutions
Our rootfs looked as follows:
```
016600: 2E 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
016610: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
016620: 00 00 00 00 00 00 00 00  00 00 00 00 00 04 D0 83 | ..............Ð
016630: 92 5A D0 83 92 5A D0 83  92 5A 61 00 02 00 00 00 | ZÐZÐZa.....
016640: 2E 2E 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
016650: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
016660: 00 00 00 00 00 00 00 00  00 00 00 00 00 04 D0 83 | ..............Ð
016670: 92 5A D0 83 92 5A D0 83  92 5A 00 00 00 00 00 00 | ZÐZÐZ......
016680: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
016690: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
0166A0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
0166B0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
0166C0: BE BE BE BE BE BE BE BE  BE BE BE BE BE BE BE BE | ¾¾¾¾¾¾¾¾¾¾¾¾¾¾¾¾
0166D0: BE BE BE BE BE BE BE BE  BE BE BE BE BE BE BE BE | ¾¾¾¾¾¾¾¾¾¾¾¾¾¾¾¾
0166E0: BE BE BE BE BE BE BE BE  BE BE BE BE BE BE BE BE | ¾¾¾¾¾¾¾¾¾¾¾¾¾¾¾¾
0166F0: BE BE BE BE BE BE BE BE  BE BE BE BE BE BE BE BE | ¾¾¾¾¾¾¾¾¾¾¾¾¾¾¾¾

016700: BE BE BE BE BE BE BE BE  BE BE BE BE BE BE BE BE | ¾¾¾¾¾¾¾¾¾¾¾¾¾¾¾¾
016710: BE BE BE BE BE BE BE BE  BE BE BE BE BE BE BE BE | ¾¾¾¾¾¾¾¾¾¾¾¾¾¾¾¾
016720: BE BE BE BE BE BE BE BE  BE BE BE BE BE BE BE BE | ¾¾¾¾¾¾¾¾¾¾¾¾¾¾¾¾
016730: BE BE BE BE BE BE BE BE  BE BE BE BE BE BE BE BE | ¾¾¾¾¾¾¾¾¾¾¾¾¾¾¾¾
016740: BE BE BE BE BE BE BE BE  BE BE BE BE BE BE BE BE | ¾¾¾¾¾¾¾¾¾¾¾¾¾¾¾¾
016750: BE BE BE BE BE BE BE BE  BE BE BE BE BE BE BE BE | ¾¾¾¾¾¾¾¾¾¾¾¾¾¾¾¾
016760: BE BE BE BE BE BE BE BE  BE BE BE BE BE BE BE BE | ¾¾¾¾¾¾¾¾¾¾¾¾¾¾¾¾
016770: BE BE BE BE BE BE BE BE  BE BE BE BE BE BE BE BE | ¾¾¾¾¾¾¾¾¾¾¾¾¾¾¾¾
016780: BE BE BE BE BE BE BE BE  BE BE BE BE BE BE BE BE | ¾¾¾¾¾¾¾¾¾¾¾¾¾¾¾¾
016790: BE BE BE BE BE BE BE BE  BE BE BE BE BE BE BE BE | ¾¾¾¾¾¾¾¾¾¾¾¾¾¾¾¾
0167A0: BE BE BE BE BE BE BE BE  BE BE BE BE BE BE BE BE | ¾¾¾¾¾¾¾¾¾¾¾¾¾¾¾¾
0167B0: BE BE BE BE BE BE BE BE  BE BE BE BE BE BE BE BE | ¾¾¾¾¾¾¾¾¾¾¾¾¾¾¾¾
0167C0: BE BE BE BE BE BE BE BE  BE BE BE BE BE BE BE BE | ¾¾¾¾¾¾¾¾¾¾¾¾¾¾¾¾
0167D0: BE BE BE BE BE BE BE BE  BE BE BE BE BE BE BE BE | ¾¾¾¾¾¾¾¾¾¾¾¾¾¾¾¾
0167E0: BE BE BE BE BE BE BE BE  BE BE BE BE BE BE BE BE | ¾¾¾¾¾¾¾¾¾¾¾¾¾¾¾¾
0167F0: BE BE BE BE BE BE BE BE  BE BE BE BE BE BE BE BE | ¾¾¾¾¾¾¾¾¾¾¾¾¾¾¾¾
```

Notice the bytes `BE BE`; this translates to no known value we should be writing
to disk in our filesystem. It's not necessarily a problem, because our
boundaries are well-defined, but we don't want to be writing unknown data to our
physical drive. This is somewhat of a tricky problem to solve, because
essentially we want to make sure that our memory layout before writing matches
what's actually written to the disk. If the memory layout is incorrect before we
write to disk, then of course the disk write is going to be incorrect. Having
the memory layout available is less straight-forward than having the disk
available, because the disk is already done for us. This warrants us building
some internal tooling for dumping memory layouts

#### Solution Part 1
Make a `DDUMP` macro that takes a `ptr`, a `size`, and a `name` and prints file,
line number, function, and name (similar to `DPRINT`). From there it prints 16
byte lines, similar to a hexdump, but the memory region pointer to by `ptr`
instead. It keeps track of an index for each line, and continues until `size`.  
  
This gives us a debugging tool to dump memory regions and confirm that our
memory regions are good before writing to disk. This massively speeds up
iteration of fixing disk write errors, because we can check validity of memory
first (and avoid a length disk debugging process). This tool provides us a ton
of power in our debugging process, because we can inspect directories in-memory
and on-disk.  
  
*Note:* We didn't include the ASCII representation in our `DDUMP`, because it's
unneeded implementation details for our purposes (we can just inspect bytes).

##### Example:
```C
// code
rootfs = calloc(rootsize, sizeof(BYTE));
if (rootfs == NULL) {
	ERR(MFS_FAILURE, "ROOTFS: malloc failed.");
}
DDUMP(rootfs, rootsize, "rootfs");
```

```
# dump
[DEBUG] rootfs.c:170: init_rootfs: rootfs DUMP:
0000: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0016: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00
# ...
```


#### Solution Part 2
If we dump our rootfs in the rootfs write routine, we see:
```
[DEBUG] rootfs.c:109: write_rootfs: rootfs DUMP:
0000: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0016: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0032: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0048: 00 00 00 00 00 00 00 00  00 00 00 00 01 00 00 00 
0064: 74 65 73 74 00 00 00 00  00 00 00 00 00 00 00 00 
0080: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0096: 00 00 00 00 00 00 00 00  00 00 00 00 00 04 a0 03 
0112: 93 5a a0 03 93 5a a0 03  93 5a 85 00 02 00 00 00 
0128: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0144: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0160: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0176: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
# garbage should start here:
0192: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0208: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0224: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0240: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
```

If we dump our freespace `Chunk` that is used to write rootfs, we see:
```
[DEBUG] rootfs.c:110: write_rootfs: chunk->buf DUMP:
0000: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0016: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0032: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0048: 00 00 00 00 00 00 00 00  00 00 00 00 01 00 00 00 
0064: 74 65 73 74 00 00 00 00  00 00 00 00 00 00 00 00 
0080: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0096: 00 00 00 00 00 00 00 00  00 00 00 00 00 04 a0 03 
0112: 93 5a a0 03 93 5a a0 03  93 5a 85 00 02 00 00 00 
0128: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0144: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0160: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0176: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
# garbage should start here:
0192: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0208: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0224: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0240: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
```

So we see that our rootfs in memory and our freespace `Chunk` in memory is
correct.  
  
Very interestingly, we see a corruption of our dot and dot dot entries in the
rootfs. Also, if we compare to our hexdump:
```
014A00: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
014A10: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
014A20: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
014A30: 00 00 00 00 00 00 00 00  00 00 00 00 01 00 00 00 | ................
014A40: 74 65 73 74 00 00 00 00  00 00 00 00 00 00 00 00 | test............
014A50: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
014A60: 00 00 00 00 00 00 00 00  00 00 00 00 00 04 A0 03 | .............. .
014A70: 93 5A A0 03 93 5A A0 03  93 5A 85 00 02 00 00 00 | Z .Z .Z.....
014A80: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
014A90: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
014AA0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
014AB0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
014AC0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
014AD0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
014AE0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
014AF0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
```

#### Solution Part 3
We've found out two things:
 1. We're writing a correct rootfs as some point, but that's not even our
    rootfs' state in memory.
 2. We're corrupting our rootfs' dot and dot entries.

Let's add a `size` to `createdir`, so the caller can specify `size`. Our root
directory allocation is different than our subdirectory allocation. We'd prefer
not to resize root, so we allocate it as a larger size. Adding a size
differentiates better between these two conditions. We overwrite root's
allocated size immediately in `createdir` by not taking a size and instead
assigning one in the function.  
  
For the corrupting rootfs' dot and dot entries problem, we first looked at our
`dir_append` function, responsible for appending a new directory to its parent's
directory vector. We changed how we handled size. To confirm our directory size
is incrementing correctly, we added:
```C
DPRINT("parent dirvec size before: %d", pdirvec[DOT].filesize);
pdirvec[pdirvec[DOT].filesize++] =
	mkdirent(cname, cstart, DIR_ATTR, CREATEDIR_SIZE);
pdirvec[pdirvec[DOT].filesize].filename[0] = (BYTE)DIR_TERMINATE;
DPRINT("parent dirvec size after: %d", pdirvec[DOT].filesize);
```

Our output:
```
[DEBUG] mfs.c:95: dir_append: pdirvec is rootfs
[DEBUG] mfs.c:98: dir_append: pdirvec is cwd
[DEBUG] mfs.c:106: dir_append: parent dirvec size before: 2
[DEBUG] mfs.c:110: dir_append: parent dirvec size after: 3
[DEBUG] mfs.c:205: fs_mkdir: Success
```

This is correct and expected.

And if we inspect our rootfs in memory:
```
0000: 2e 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0016: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0032: 00 00 00 00 00 00 00 00  00 00 00 00 00 04 07 07 
0048: 93 5a 07 07 93 5a 07 07  93 5a 53 00 03 00 00 00 
0064: 2e 2e 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0080: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0096: 00 00 00 00 00 00 00 00  00 00 00 00 00 04 07 07 
0112: 93 5a 07 07 93 5a 07 07  93 5a 53 00 02 00 00 00 
0128: 74 65 73 74 00 00 00 00  00 00 00 00 00 00 00 00 
0144: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0160: 00 00 00 00 00 00 00 00  00 00 00 00 00 04 07 07 
0176: 93 5a 07 07 93 5a 07 07  93 5a 57 00 02 00 00 00 
```

(Our directory entries are 64 bytes) We see the dot, dot dot, and newly created
test directory entries. This is correct and expected.  
  
And if we inspect our rootfs on disk:
```
014A00: 2E 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
014A10: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
014A20: 00 00 00 00 00 00 00 00  00 00 00 00 00 04 07 07 | ................
014A30: 93 5A 07 07 93 5A 07 07  93 5A 53 00 03 00 00 00 | Z..Z..ZS.....
014A40: 2E 2E 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
014A50: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
014A60: 00 00 00 00 00 00 00 00  00 00 00 00 00 04 07 07 | ................
014A70: 93 5A 07 07 93 5A 07 07  93 5A 53 00 02 00 00 00 | Z..Z..ZS.....
014A80: 74 65 73 74 00 00 00 00  00 00 00 00 00 00 00 00 | test............
014A90: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
014AA0: 00 00 00 00 00 00 00 00  00 00 00 00 00 04 07 07 | ................
014AB0: 93 5A 07 07 93 5A 07 07  93 5A 57 00 02 00 00 00 | Z..Z..ZW.....
014AC0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
014AD0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
014AE0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
014AF0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
```

This is correct and expected - it matches our in-memory rootfs. Fixing how we
handled size and systematically debug printing at each step fixed the issue.  


--------------------------------------------------------------------------------
## Freespace
Finally, we'll design a system to manage our freespace. We want a defined
allocator/deallocator, so we can have this functionality encapsulated and simply
call the freespace allocator. This will allow us to unit test our freespace
allocator as a separate unit. From there, we'll simply call our freespace
allocator and it will manage the handling of the FAT. It's the owner of that FAT
by design, so everything must talk to our API. This also provides us flexibility
to change our low-level storage scheme with the FAT behind this abstraction
layer. Our API does not need to know about the FAT, and we'll be able to
trivially implement an extents-based filesystem if we so choose at a later
point.  
  
As indicated by the `VCB`, we use a FAT for our logical filesystem's
implementation. FAT is a simple design that works well for small filesystems,
however acquiring freespace means scanning the entire FAT table. We do not want
our client aware of how they must acquire freespace.  
  
Our freespace provides the caller with a `Chunk`, which they are allowed to
write to. The `Chunk` contains two public members, `buf` and `size` - `buf` is
the buffer the caller may write to and `size` is the size of the buffer. The
`Chunk` contains a private member that the caller should disregard, an array of
clusters - this array is the clusters as they are represented in the FAT.  
  
The caller may call `free_alloc` with a save pointer to obtain a `Chunk`. The
save pointer is used to allow dynamically sized `Chunks` based on repeat calls.
For example, if the caller calls `free_alloc` `n` times in a row, they will get
increasingly larger `Chunks`. This is done to facilitate a dynamic adjustment to
larger file sizes. The underlying implementation increases the size by
`(n - 1)^2`.

After writing to a `Chunk` the caller must call `free_commit` with that `Chunk`.
This writes the `Chunk` to disk and frees the allocated memory. Again, the
caller does not need to know how the FAT table is storing on disk, and they are
simply given a buffer and a size to write to. They can (and should) change the
public member size to how much they've written. We write based on the recieved
size.
  
For `ROOTFS` we could:
 1. Have it find it's own FAT clusters (since they're preassigned in
    `init_fat`), and then have it allocate it's own `Chunk`, then commit the
    `Chunk`.
 2. Use `write_data`, which uses `traverse_fat` to navigate a prexisting FAT
    chain and write data to the chain (on disk).

This purposes a general write policy we should set forth (and plan):
 1. In the case of "some" data, we use `free_alloc` to provide a buffer for
    "some" data, and then `free_commit` commits that data.
     * This is in the case that the caller needs an new allocation and doesn't
       already have it (e.g., a new directory or file).
 2. In the case that a caller already has an allocation (i.e., entries in the
    FAT), we use read/write data to access the FAT entries on disk.
     * We also provide an optionally specified `clusters` for how many
       clusters/FAT entries the caller wants to read/write.
 3. In the case that a caller needs to free their space on disk, we provide
    `free_release` to release ownership of that space.
 4. In the case that a caller already has an allocation, but needs to modifying
    its existing FAt entries (i.e., it can just allocate fresh FAT entries - it
    *needs* to follow an already existing chain), we provide shrink/grow.
    Shrink/Grow allow modifiyng an existing FAT chain.
     * Under the hood these just use `free_release` to shrink whilst preserving
       the existing FAT chain and `free_alloc` to grow whilst preserving the
       existing FAT chain.

This covers all cases of:
 1. New allocation.
 2. Read/Write existing allocation.
 3. Release allocation.
 4. Resize allocation.


### Discussion
We have a `Chunk`. A `Chunk` is a variable storage allocation unit that we'll give out.  
  
We call `free_alloc()` - that provides a `Chunk` of storage that the caller can
write to, with a size. They're given a buffer to in the `Chunk`. `free_alloc`
handles where to find this `Chunk` with the FAT and stores each cluster in a
clusters array. `free_alloc` doesn't do anything yet.  
  
The caller fills their chunk with data and calls `free_commit()`. `free_commit()`
handles the actual writing of that chunk to the FAT and filesystem, and also
frees the chunk.  
  
The reason for this is:
 * We were requested to have a freespace handler on-top of the FAT
 * We can have a normalized unit of of allocation
 * We also have the ability to expand the allocation unit based on sequential requests

#### Example
 * A caller recieves an allocation unit - they immediately fill it.
 * We give them another with the size doubled - they immediately fill that.
 * We give them another with that size doubled (scaling to file type demands).


### Implementation
#### `free_commit`
After bypassing our `free_alloc` routine using `init_fat` to reserve the
`ROOTFS` and `init_rootfs` to allocate a reserved `Chunk` outside of
`free_alloc`, we needed to confirm `free_commit` was still comitting properly
with the bypass. We compared are debug output as follows:

##### Writing Normally:
```
[DEBUG] freespace.c:180: free_commit: cluster: 121
[DEBUG] freespace.c:183: free_commit: next: 122
[DEBUG] api.c:143: write_cluster: lba_pos: 121
[DEBUG] api.c:146: write_cluster: lba_count: 1
[DEBUG] freespace.c:190: free_commit: FAT cluster key: 121
[DEBUG] freespace.c:191: free_commit: FAT cluster value: 122
[DEBUG] freespace.c:195: free_commit: Reached END_OF_FILE
[DEBUG] freespace.c:196: free_commit: idx: 8
[DEBUG] freespace.c:197: free_commit: bufidx: 3584
[DEBUG] freespace.c:198: free_commit: cluster: 122
[DEBUG] freespace.c:204: free_commit: FAT cluster key: 122
[DEBUG] freespace.c:205: free_commit: FAT cluster value: 123
[DEBUG] freespace.c:206: free_commit: FAT cluster end of file: 123
[DEBUG] freespace.c:208: free_commit: FAT cluster 123: 65528
```

##### Writing `ROOTFS`:
```
[DEBUG] freespace.c:180: free_commit: cluster: 85
[DEBUG] freespace.c:183: free_commit: next: 86
[DEBUG] api.c:143: write_cluster: lba_pos: 85
[DEBUG] api.c:146: write_cluster: lba_count: 1
[DEBUG] freespace.c:190: free_commit: FAT cluster key: 85
[DEBUG] freespace.c:191: free_commit: FAT cluster value: 86
[DEBUG] freespace.c:195: free_commit: Reached END_OF_FILE
[DEBUG] freespace.c:196: free_commit: idx: 4
[DEBUG] freespace.c:197: free_commit: bufidx: 1536
[DEBUG] freespace.c:198: free_commit: cluster: 86
[DEBUG] freespace.c:204: free_commit: FAT cluster key: 86
[DEBUG] freespace.c:205: free_commit: FAT cluster value: 87
[DEBUG] freespace.c:206: free_commit: FAT cluster end of file: 87
[DEBUG] freespace.c:208: free_commit: FAT cluster 87: 65528
```
We see identical behaviour even with the bypass. Our `ROOTFS` allocation
routines are canonical with our normal freespace allocation, and the systems
play nicely with eachother.

#### Garbage on Disk
According to malloc(3), **the memory is not initialized.** This can be a big
problem for us when we allocate memory and write to disk (it was a big problem).
Very often we have a case where we only write to the portion of a buffer,
because we've allocated in units of 512 bytes but we fill `n` bytes, where `n <
512^k`. malloc(3) is inconsistent in this case and a source of bugs, because
writing unitialized data to disk is a source of bugs. Our disk is initially
zeroes, and we don't want to write data unless the data is to be explicitly
written. In our common case, it's very possible for malloc(3) to put garbage in
the memory buffer because it's unitialized, us only fill a portion of the
buffer, and then write garbage to disk.  
  
##### Solution
When we allocate a buffer that's to be written to disk, we use calloc(3), so
that we don't write initialized data to we don't mean to to disk. calloc(3)
initializes all the data at the cost of a memset(3), but this cost is worth
keeping our disk's state intact (all zeroes if there's not data), and not
inadvertantly writing garbage to disk.

###### Examples
```C
// freespace.c
// We need to calloc(3) here because we may write unitialized data to disk;
// we want that null space to be zeroes, so we don't inadvertantly write
// garbage (i.e., with (malloc(3)).
chunk->buf = calloc(*saveptr, sizeof(BYTE));
if (chunk->buf == NULL) {
	free(chunk->clusters);
	free(chunk);
	ERR(NULL, "free_alloc: calloc failed.");
}

// path.c
// calloc(3) instead of malloc(3) so we don't inadvertently write garbage to
// disk (malloc(3) is unitialized and what we may write is larger than what
// we may initialize).
DIRENT *dir_buffer = calloc(DIRENT_PER_CLUSTER(vcb), sizeof(DIRENT));
if (dir_buffer == NULL) {
	return NULL;
}
```


##### Discussion
We were aware of the possibility of this ahead of time, so we did calloc(3) in
some places. In other places we tried to see if we could get away with malloc(3)
(and avoiding a memset(3)). After analyzing our hexdump and dumping cwd in a
test case, we saw:
```
# dump
[DEBUG] test.c:238: TEST_Mkdir: cwd DUMP:
# dot
0000: 2e 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0016: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0032: 00 00 00 00 00 00 00 00  00 00 00 00 00 04 d5 b0 
0048: 93 5a d5 b0 93 5a d5 b0  93 5a 58 00 03 00 00 00 

# dot dot
0064: 2e 2e 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0080: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0096: 00 00 00 00 00 00 00 00  00 00 00 00 00 04 d5 b0 
0112: 93 5a d5 b0 93 5a d5 b0  93 5a 53 00 02 00 00 00 

# foo
0128: 66 6f 6f 00 00 00 00 00  00 00 00 00 00 00 00 00 
0144: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0160: 00 00 00 00 00 00 00 00  00 00 00 00 00 04 d5 b0 
0176: 93 5a d5 b0 93 5a d5 b0  93 5a 00 00 02 00 00 00 

# DIR_TERMINATE
0192: 00 be be be be be be be  be be be be be be be be 
0208: be be be be be be be be  be be be be be be be be 
0224: be be be be be be be be  be be be be be be be be 
0240: be be be be be be be be  be be be be be be be be 
```
Notice all the garbage at the end (e.g., `be be`). We've assigned the
`DIR_TERMINATE` byte as the first byte of the last directory entry. However,
after that, we're writing a bunch of garbage to disk where there should be
zeroes, because of malloc(3) having garbage in this specific instance. Not only
do we not want to write this to disk, this is also a source of major
inconsistency in our handling. Unitialized data is a famous C bug that has been
troublesome over the years. We should avoid it if we're not initializing all our
data in malloc, or we don't have a well-thought reason to cope with it.  
  
After using calloc:
```
# dot
0000: 2e 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0016: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0032: 00 00 00 00 00 00 00 00  00 00 00 00 00 04 6b b4 
0048: 93 5a 6b b4 93 5a 6b b4  93 5a 58 00 03 00 00 00 

# dot dot
0064: 2e 2e 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0080: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0096: 00 00 00 00 00 00 00 00  00 00 00 00 00 04 6b b4 
0112: 93 5a 6b b4 93 5a 6b b4  93 5a 53 00 02 00 00 00 

# foo
0128: 66 6f 6f 00 00 00 00 00  00 00 00 00 00 00 00 00 
0144: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0160: 00 00 00 00 00 00 00 00  00 00 00 00 00 04 6b b4 
0176: 93 5a 6b b4 93 5a 6b b4  93 5a 00 00 02 00 00 00 

# DIR_TERMINATE
0192: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0208: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0224: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0240: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
```
This is reflective of what the disk's state should be and is okay to write!

##### Miscellaneous
```C
// sizeof(BYTE) resolves down to one, because calloc(2)'s allocation unit is
// bytes. This is OK and expected - we want rootsize in BYTEs.
```

###### Solution
This is correct logic.


--------------------------------------------------------------------------------
## Milestone 1 Task List
### Task List 1
 * Write-up - More detail on hexdump and other things we discussed (e.g., editing).
 * Freespace - Use our freespace system for everything.
  * Change it to accept a size.
  * Temporarily deprecate the "scaling" size
 * Debug and test cases.
  * `DPRINT` macro, as follows: `DPRINT("FAT cluster key: %d", cluster);`
   * nop if we have debug off
   * Prints line number and function
   * Test cases for edge cases
   * Handle directory management - only tested for one single instance of rootfs
   * Memory debugging with ASAN and valgrind
   * Confirm hexdump is as expected
   * Confirm nested subdirectories work
   * Confirm files work
   * Using `XXX` flag to mark things that need addressed
### Task List 2
 * Split everything into separate compilation units
 * Make the `VCB` and `ROOTFS` global - their initialization is done in the `fsInit.c`
 * FAT may also need to be global, but we need to debate the ownership policy of
   that
 * Finish the freespace wrapper
 * We need to hexdump stuff and confirm accuracy
 * Directory handling might need work
 * FAT handling needs work
### Task List 3
 * Global the VCB and ROOTFS
 * Fix broken things
 * `.` and `..` need better handling
 * Parent cluster is designed poorly
 * Other API clean-up, changes, and improvements
 * Dedicated freespace management (just uses the FAT, but is wrapper dedicated
 to controlling it; implies only freespace can modify the FAT)
  * Abstraction layer over the FAT for separation of concerns and unit testing
  * Freespace allocator that reads the FAT and abstracts it to the caller 


-------------------------------------------------------------------------------
## Milestone 1 Design
### Design Solutions 1
 * `dirent.h:init_vcb()` for initialization of the VCB.
 * `dirent.h:fat_calc()` for useful calculations for FAT.
 * `dirent.h:sectors_per_cluster()` for calculating sectors per cluster.
 * `api.h:traverse_fat()` to traverse the FAT from a starting cluster, with a
   callback. Useful for either `mkdir` when the directory has multiple clusters
   of directory entries, or when a file spans multiple clusters and we're
   reading it.
 * `api.h:next_cluster()` for an iterator to find the next cluster in the FAT.
   Is the iterator used in `traverse_fat`.
 * `api.h.mkdirent()` for how to make a single directory entry, given a cluster 
   (**BROKEN AND CHANGES OFTEN**).
 * `api.h:write_cluster()` is our high-level wrapper to write to disk. We write
   in entire clusters instead of blocks. Our FAT API understands clusters
   through the FAT table, but don't necessarily need to know exact blocks.
 * `api.h:read_cluster()` same as above, but for read. Both are unimplemented.
   These functions should both write the FAT and its copy to block 1 and 2 (VCB
   is block 0), and write the cluster (if any modifications to FAT and cluster).
 * `api.h:createdir()` for the general idea of how to initialize a directory and
   its directory entries (including the `.`, `..`, and `DIR_TERMINATE` entries).
 * `mfs.c:fs_mkdir()` for the final API on how to make a directory. This
   function handles parsing the path, to which is should hand each tree of the
   path to parse down the FAT looking for those path names. Finally it will call
   the other functions to make a directory entry when it's at the final node in
   the path.
 * Review the `VCB` struct in `dirent.h`. A lot of this information is
   probably not necessary for our application, but for now it doesn't really
   hurt anything to include (we'll just initialize it and not use it). This is
   what the VCB should look like though, and we can obtain information from
   that. The one thing should we should think about adding (i.e., removing an invalid
   and replacing the invalid with this) is a volume size, or some way of
   computing it. If we have `sectors_per_cluster`, `bytes_per_sector`, and total
   clusters, then we can compute the total volume size.
 * Review all the macros/globals in `types.h`. They provide information and insight
   into values we need to be aware of.


### Design Solutions 2
 * `fat_macros.h` for macros that take the VCB and calculate all the necessary
   FAT calculations. These macros then inline the calculation (for efficiency
   vs. a stack frame for a function), and are easier to use. The compiler might
   have inlined functions, but this guarantees it.
 * `rootfs.c:init_rootfs()` for initialization of the rootfs. Since this is a very
   special data type to us, this is accompanied by a `typedef` that we'll use for
   the rootfs: `ROOTFS`.  The alternative is a `struct` - that's really just
   an overcomplication though, since the rootfs is just an array of
   bytes with a size. `ROOTFS` has to be a pointer since it's dynamically allocated
   from the VCB (we need to know the VCB first). This should be OK, because we
   always keep the rootfs in memory. Given that a FAT directory entry is 32
   bytes, and our rootfs is allocated to contain 512 directory entries (as is
   common for a FAT16 rootfs), we *potentially* need to fill the rootfs from
   multiple clusters. For example, if our cluster size is the same as block size
   (and block size is 512 bytes), then the rootfs will span `(64 * 32) / 512 = 4`
   clusters - in fact, this is the common case with the assignment specification. We
   can potentially make a smaller rootfs, if this is unreasonable. Either way,
   it's very likely the rootfs spans multiple clusters, unless it's max size is
   32 directory entries!

### Logging and Debug
 * Made some macros for status output that log to syslog(8) and return an error
   code. This is done to inline the code and avoid a stack frame. We are the
   filesystem, so it makes sense to take advantage of syslog and log to the
   operating system.
 * Instead of sprinkling `#define` guards everywhere to have a debug mode, made a
   domain-specific print function to take a print level (e.g., `DEBUG`) and a
   message. That can be used anywhere we want to print to stdout, and the
   verbosity can be silenced or increased in one place. This avoids the need to
   wrapper many print functions throughout the code in `#define` guards for having
   long-standing debug statements that we may want to silence at a later point,
   but don't want to remove. This also allows varying levels of logging and
   different verbosity for the fileystem.
   * We implemented our `DPRINT` macro instead to accomplish this. It was easier
    to inline and avoid a stack frame.


--------------------------------------------------------------------------------
## Milestone 2
### Goals
Make directory (md), list directory (ls), print working directory (pwd) and change directory (cd).

This means that the following functions must be implemented and functional:
 * `parse_path`
 * `fs_setcwd`
 * `fs_getcwd`
 * `fs_isFile`
 * `fs_isDir`
 * `fs_mkdir`
 * `fs_opendir`
 * `fs_readdir`
 * `fs_closedir`
 * `fs_stat`
And optimally complete
 * `fs_delete`
 * `fs_rmdir`

### Parse Path Check
Our parse path check looked as follows:
```C
```

That's a lot of code we're having to rewrite - that may change too!  
To avoid having a fragile API of similar code, while avoiding the additional
complications of a "checker" function, we made a macro to inline all this code
when we need to call parse_path. The benefits of this are that we don't rewrite
a bunch of code that we may need to change, and we still inline and avoid the
complications (and stack frame) or a checker function.

### Issues and Resolutions
#### MFS Issues 1
 * For `is_directory` and `load_directory` do we want to take an address
   (pointer) to a stack variable, or just pass the stack variable directly and
   have a copy be created on those function's stack?
 * In `fs_setcwd` do we want constantly free the old cwd and realloc for a new
   cwd, or do we want to simply have cwd be a buffer (like rootfs) that we copy
   directly into?
 * A consistent handling for cwd's size needs to be defined, since it can vary
   across directory vectors.
 * We reuse filesize for the record length of a directory vector, but previously
   we set filesize as `0` in `createdir`. We need to decide on if this is what
   we want to commit too, or if we want to include a record length in our
   directory entry (that entails an enlarged directory entry, and we'll want to
   pack to a set bytes to keep our "clean" offsetting of powers of two in our
   filesystem). Also, what does "filesize" mean? When we say record length, we
   know an integer amount of records; when we say filesize, we mean filesize in
   bytes. Do we then want to define a macro to convert this appropriately, or do
   we want to handle this differently altogether?
 * `fs_getcwd` takes a `pathname` and a `size`; however, returning the cwd's
   name is simply the dot entry of the cwd. That operation does not require
   either of those parameters. We need to access how we're handling that and why
   we're given those parameters (what purpose do they serve if that's how we
   retrieve the cwd?).
 * Again, a handling of size: In our freespace allocator, we allow the size of
   what's allocated in blocks. However, when we memcpy(2) a directory vector to our
   freespace buffer, we have three different competing sizes: `chunk->size`
   (number of blocks), `chunk->buf` (size in BYTES), and `DIRENT*` (a vector of
   directory entries, which are each 64 bytes and there's multiple). We need to
   address how to reconcile all those different sizes.
 * In `parse_path` we have a variety of error codes. We're discussing on how
   exactly we want that API to look.
 * In our expected API, we have a `unsigned char fileType` in `fs_diriteminfo` -
   we need to decide what exactly is the information we need to provide and how
   we want to provide it. Currently we just set that to our attribute `BYTE`,
   which is incorrect; however, we could store that information in our attribute
   `BYTE`, or add that information as a `BYTE` to our directory entry. Again
   this requires that same problem as `filesize`. What `fileType` do we want to
   keep track of in our implementation? How do we want to design that API?

#### MFS Issues 2
##### `destroy_path_info`
Had a nasty memory leak that was slipping through multiple cleanup routines:
```
=================================================================
==1203==ERROR: LeakSanitizer: detected memory leaks
Direct leak of 5 byte(s) in 1 object(s) allocated from:
    #0 0x7f9f0eaf2818 in strdup (/usr/lib/gcc/x86_64-pc-linux-gnu/14/libasan.so.8+0xf2818)
    #1 0x5592197002c1 in parse_path /home/agge/school/csc415/fs/path.c:140
    #2 0x5592197007bf in fs_mkdir /home/agge/school/csc415/fs/mfs.c:100
    #3 0x5592196fd696 in TEST_Mkdir /home/agge/school/csc415/fs/test.c:167
    #4 0x5592196f6123 in main /home/agge/school/csc415/fs/fsshell.c:633
    #5 0x7f9f0e74222d in __libc_start_call_main ../sysdeps/nptl/libc_start_call_main.h:58
SUMMARY: AddressSanitizer: 5 byte(s) leaked in 1 allocation(s).
make: *** [Makefile:70: run] Error 1
```
At first, the destructor was implemented for `PathInfo` because the memory
allocation was oversighted.  
  
Then, a destructor was implemented for `PathInfo`, but it was possible to take
execution paths where `PathInfo` wasn't destroyed.  
  
Finally, every execution path was tracked down and the memory leak went after
after a robust step-through of every branch to destroy PathInfo.

The issue ended up being in the `PARSE_PATH_CHECK` macro, which was used
everywhere and got overlooked. It also propogated everywhere because it got
overlooked. However, keeping a single-access point was still a significant
advantage because it only had to be changed there (and thus changed every other
part we unrolled `PathInfo`. Our design here made our life a lot easier, but we
need to not overlook the single-access point that propogates to everything else
because it's an inline macro!

#### `fs_mkdir` Part 1
After implementing Milestone 2, it was time to move onto unit testing to confirm
functionality. The first on that task list was `fs_mkdir`, which brings together
a lot of systems we want to get hammered out. The obvious way of testing is to
visually inspect the hexdump, but upon first inspection it the directory was not
made. This prompted more granular testing with DPRINT statements to analyze the
control flow of `fs_mkdir`  
  
We found that we were never exiting our `PARSE_PATH_CHECK`:
```
[DEBUG] mfs.c:100: fs_mkdir: PARSE_PATH_CHECK entered
```
We expect `PARSE_PATH_CHECK exited` if we've successfully completed our
`PARSE_PATH_CHECK`.  
  
Ah, our `parse_path` does not handle relative pathnames at all. As our
instructor gave us the mock for `parse_path`, it's a safe assumption to make
that we do not need to handle relative pathnames. However, that's an important
implementation detail to consider in scaling our design.  
  
We changed `fs_mkdir("test", 0);` to `fs_mkdir("/test", 0");` in our test suite.  
 
Even after changing to absolute paths, we were still not exiting
`PARSE_PATH_CHECK` as expected. After adding `DPRINT` to `parse_path`, we found
this information:
```
DEBUG] path.c:138: parse_path: idx: -2
[DEBUG] path.c:141: parse_path: Found last component of path: test
[DEBUG] path.c:151: parse_path: Last component is root
```
test should not be found, so `idx: -2` is correct (our sentinel value for not
found). However, last component of path is both test and root. That's not
correct!

After some more debugging of `parse_path`, it was found that the check routine
was too aggressive and we were filtering out good results. We arrived at the
following output:
```[DEBUG] mfs.c:101: fs_mkdir: PARSE_PATH_CHECK exited
[DEBUG] mfs.c:107: fs_mkdir: PathInfo check entered
[DEBUG] mfs.c:121: fs_mkdir: PathInfo check exited
[DEBUG] mfs.c:125: fs_mkdir: last_element: test
[DEBUG] mfs.c:133: fs_mkdir: idx found: -2
[DEBUG] mfs.c:137: fs_mkdir: Directory vector size: 8
[DEBUG] mfs.c:142: fs_mkdir: Chunk size: 8
=================================================================
==8916==ERROR: AddressSanitizer: heap-buffer-overflow on address 0x502000000198 at pc 0x7f5231ef65a0 bp 0x7ffc5b361af0 sp 0x7ffc5b361298
```
That's good. Everything is as expected, except we changed our freespace API from
taking blocks to taking bytes. After adjusting that:
```
[DEBUG] mfs.c:101: fs_mkdir: PARSE_PATH_CHECK exited
[DEBUG] mfs.c:107: fs_mkdir: PathInfo check entered
[DEBUG] mfs.c:121: fs_mkdir: PathInfo check exited
[DEBUG] mfs.c:125: fs_mkdir: last_element: test
[DEBUG] mfs.c:133: fs_mkdir: idx found: -2
[DEBUG] mfs.c:137: fs_mkdir: Directory vector size: 4096
[DEBUG] mfs.c:142: fs_mkdir: Chunk size: 4096
[DEBUG] freespace.c:134: free_commit: Entered
[DEBUG] freespace.c:146: free_commit: Passed error
[DEBUG] freespace.c:150: free_commit: size: 8
[DEBUG] freespace.c:171: free_commit: FAT cluster key: 837
[DEBUG] freespace.c:172: free_commit: FAT cluster value: 838
[DEBUG] freespace.c:171: free_commit: FAT cluster key: 838
[DEBUG] freespace.c:172: free_commit: FAT cluster value: 839
[DEBUG] freespace.c:171: free_commit: FAT cluster key: 839
[DEBUG] freespace.c:172: free_commit: FAT cluster value: 840
[DEBUG] freespace.c:171: free_commit: FAT cluster key: 840
[DEBUG] freespace.c:172: free_commit: FAT cluster value: 841
[DEBUG] freespace.c:171: free_commit: FAT cluster key: 841
[DEBUG] freespace.c:172: free_commit: FAT cluster value: 842
[DEBUG] freespace.c:171: free_commit: FAT cluster key: 842
[DEBUG] freespace.c:172: free_commit: FAT cluster value: 843
[DEBUG] freespace.c:171: free_commit: FAT cluster key: 843
[DEBUG] freespace.c:172: free_commit: FAT cluster value: 844
[DEBUG] freespace.c:180: free_commit: FAT cluster key: 844
[DEBUG] freespace.c:181: free_commit: FAT cluster value: 845
[DEBUG] freespace.c:182: free_commit: FAT cluster end of file: 845
[DEBUG] mfs.c:174: fs_mkdir: Success
[TEST] TEARDOWN: TEST_mkdir
System exiting
[DEBUG] rootfs.c:86: write_rootfs: rootsize: 2048
=================================================================
==43==ERROR: AddressSanitizer: heap-use-after-free on address 0x51d000002880 at pc 0x7f1e689c3c61 bp 0x7ffe7edd78c0 sp 0x7ffe7edd7078
```
This is good output. We see our `fs_mkdir` performing to our expectations. We see
our freespace allocator and FAT performing to our expectations. We'll
investigate that `heap-use-after-free` at the end.  
  
The issue is that we call our `destroy_dirvec` routine after already freeing
`PathInfo`. We should free the directory vector in `PathInfo` and have it be
wholly responsible for its allocations. If we need to `load_directory` a child
directory vector, then at the point we're responsible for the memory. For
`PathInfo` though that's a clear case of `PathInfo`'s ownership.

Additionally, when we were constructing `PathInfo` we were assigning its
`parent_dir` directly the pointer of the parent directory. In the case of
`ROOTFS`, then this also frees `ROOTFS`. We solved this by allocating space for
a new parent directory whenever we construct a `PathInfo`. Although that can
potentially produce double-allocations, it keeps `PathInfo`'s owernship to
itself and doesn't have conflicting ownership with already existing pointers.
This is a better and less convulated ownership model.  
  
Now if we search for the string `2E 2E` (dot dot) in our hexdump, we should find
both directories (root and the new one we created). We do! However, we
find the directory from `fs_mkdir` is at a huge offset from root - almost 30k
lines in the hexdump. We're running with our complete test suite that tests
freespace too; that's potentially responsible for the huge offset, because of
how much freespace we allocated testing our freespace allocator. Let's only
include `TEST_Mkdir` from our test suite and see if the offset is more sane.  
  
We also notice in this investigation that other things seem off too (our new
directory is not in root's directory vector), so we'll need to conduct a robust
investigation.
```
[DEBUG] mfs.c:101: fs_mkdir: PARSE_PATH_CHECK exited
[DEBUG] mfs.c:107: fs_mkdir: PathInfo check entered
[DEBUG] mfs.c:121: fs_mkdir: PathInfo check exited
[DEBUG] mfs.c:125: fs_mkdir: last_element: test
[DEBUG] mfs.c:133: fs_mkdir: idx found: -2
[DEBUG] mfs.c:137: fs_mkdir: Directory vector size: 4096
[DEBUG] mfs.c:142: fs_mkdir: Chunk size: 4096
[DEBUG] freespace.c:134: free_commit: Entered
[DEBUG] freespace.c:146: free_commit: Passed error
[DEBUG] freespace.c:150: free_commit: size: 8
[DEBUG] freespace.c:171: free_commit: FAT cluster key: 837
[DEBUG] freespace.c:172: free_commit: FAT cluster value: 838
[DEBUG] freespace.c:171: free_commit: FAT cluster key: 838
[DEBUG] freespace.c:172: free_commit: FAT cluster value: 839
[DEBUG] freespace.c:171: free_commit: FAT cluster key: 839
[DEBUG] freespace.c:172: free_commit: FAT cluster value: 840
[DEBUG] freespace.c:171: free_commit: FAT cluster key: 840
[DEBUG] freespace.c:172: free_commit: FAT cluster value: 841
[DEBUG] freespace.c:171: free_commit: FAT cluster key: 841
[DEBUG] freespace.c:172: free_commit: FAT cluster value: 842
[DEBUG] freespace.c:171: free_commit: FAT cluster key: 842
[DEBUG] freespace.c:172: free_commit: FAT cluster value: 843
[DEBUG] freespace.c:171: free_commit: FAT cluster key: 843
[DEBUG] freespace.c:172: free_commit: FAT cluster value: 844
[DEBUG] freespace.c:180: free_commit: FAT cluster key: 844
[DEBUG] freespace.c:181: free_commit: FAT cluster value: 845
[DEBUG] freespace.c:182: free_commit: FAT cluster end of file: 845
[DEBUG] mfs.c:174: fs_mkdir: Success
[TEST] TEARDOWN: TEST_mkdir
System exiting
[DEBUG] rootfs.c:86: write_rootfs: rootsize: 2048
=================================================================
==43==ERROR: AddressSanitizer: heap-use-after-free on address 0x51d000002880 at pc 0x7f1e689c3c61 bp 0x7ffe7edd78c0 sp 0x7ffe7edd7078
```
Well, this is an obvious reason:
```C
int dir_append(DIRENT *pdirvec, DIRENT *cdirvec) { return -1; }
```
We left a stub for the append procedure, that we didn't implement!  
  
###### Solution
In light of all the aforementioned design challenges, a final solution was
decided upon (very much following UNIX principles):
 * `PathInfo` contains a *weak* pointer to the parent directory. It assumes no
   ownership.
 * `fs_mkdir` uses set/get cwd to momentarily change the cwd to where the new
   directory is to be made. It then changes back to the previous cwd after the
   operation.
    * This is done so that `PathInfo` can maintain a weak pointer and not assume
      ownership responsibility. cwd (and rootfs) have the owning pointers,
      giving them complete control to manage their memory and disk I/O.
    * What fundamentally triggered this design is the memory and I/O mismatch
      that arose from `PathInfo` containing an owning pointer. It's very easy
      for cwd/rootfs to get in a state where their current in-memory storage is
      not reflective of their on-disk storage. There had to be a novel way to
      maintain ownership and not have state mismatch. That novel way was
      minimize the state management and instead offload state upon our two
      persistent global states: cwd and rootfs.
    * This has the additional modularity benefit of set/get cwd being entirely
      responsible for the current *working* directory where operations are being
      performed.
    * It also reduces the likelihood of multiple pointers pointing the same the memory
      address and double-freeing.
 * `PathInfo` effectively has only two states to manage: either rootfs or cwd.
   Everything else can perform its operations through one of those two states
   without adding more state management, more pointer management, and more
   sources of invalid memory or disk.

#### `fs_mkdir` Part 2
After thoroughly testing and debugging `mkdir` of one directory in root, we
moved on to more robust testing.  
  
We should be able to `mkdir` a new directory inside of the newly created 
directory (`/test`):
```bash
/test/foo
```
We should also be able to create:
```bash
/bar
```
We define our goals as being able to simulate the following use-case scenario:
```C
fs_mkdir("/test", 0);
fs_setcwd("/test");
fs_setcwd("/");

fs_mkdir("/test/foo", 0);
fs_setcwd("/test");
fs_setcwd("/test/foo");
fs_setcwd("/");

fs_mkdir("/bar", 0);
fs_setcwd("/bar");
fs_setcwd("/");
```
We assert expected conditions and set many breakpoints at each goal so we can
systematically debug each step.  
  
We immediately ran into issues:
```
fsshell: test.c:194: TEST_Mkdir: Assertion `strncmp(rootfs[count].filename, "test", 4) == 0' failed.
```
Which we responded to with:
```C
TPRINT("rootfs[%d].filename: %s", count, rootfs[count].filename);
```
And found:
```
[TEST] test.c:194: TEST_Mkdir: rootfs[3].filename: 
```
We need to investigate that.  
  
We weren't incrementing directory size correctly. We used postfix when making
the next directory (make new directory at current size and then increment), when
we should have used prefix (increment first, then make new directory at new
size).  
  
We also weren't assigning our `DIR_TERMINATE` `BYTE` correctly in the same unit,
because of similar problems. After sorting out our handling of size correctly,
we made it further in our tests.

Our next break:
```
fsshell: test.c:201: TEST_Mkdir: Assertion `cwd[dterm].filename[0] == (BYTE)DIR_TERMINATE' failed.
```
So after we `set_cwd` to `/test` our `DIR_TERMINATE` BYTE is incorrect. There's
a couple places to investigate on this: `fs_mkdir` and `fs_setcwd`. We feel
reasonably confident about our `fs_mkdir` testing, so we'll look at `fs_setcwd`
first.

We find this right before our assertion fail:
```
[DEBUG] mfs.c:363: fs_setcwd: MFS_NOT_FOUND
```
We're returning a `MFS_NOT_FOUND` from `PathInfo.index` even though it should be
valid index because we just `mkdir /test`. We investigate by `DPRINT` our tokens
in `strtok_r` of `parse_path`. We find that we reach our tokens correctly, but
still return `MFS_NOT_FOUND`:
```
[DEBUG] path.c:121: parse_path: token1: test
[DEBUG] path.c:127: parse_path: idx: -2
[DEBUG] path.c:130: parse_path: Found last component of path: test
```
We use `strcmp`, but we don't explicitly NULL-terminate our filename, instead we
let `calloc(2)` pad with zeroes. This causes `strcmp` to fail and we never find
a filename even if it exists!  
  
We change `FILENAME_SIZE` to always account space for a NULL-terminator and we
always add a NULL-terminator to `filename`. We lose one byte of space for
filename (the reason we originally had it this way), but we gain nice things
like being able to use glibc's string functions. We opt for the nice things over
a longer filename, especially since we want our filesystem to play nicely with
glibc.  
  
Just to make extra sure our patch works, we add a `DPRINT` to
`find_in_directory` to confirm we can find filename's in our directories.  
  
After further debugging we find:
```
[DEBUG] path.c:35: find_in_directory: Looking for filename: test
[DEBUG] path.c:39: find_in_directory: Current filename: .
[DEBUG] path.c:39: find_in_directory: Current filename: ..
[DEBUG] path.c:53: find_in_directory: Filename not found: test
```
So either the directory vector passed to `find_in_directory` (`ROOTFS` in this
case) doesn't have the `test` directory, or `find_in_directory` has a bug.  
  
After memory dumping `ROOTFS` as this specific point we found that we were
appending our new directory AFTER `DIR_TERMINATE`, so `find_in_directory` which
stops at `DIR_TERMINATE` was not finding any directories. This is incorrect: We
should be replacing `DIR_TERMINATE` with the new directory and shifting it after
the new directory.
```
# dump
0000: 2e 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0016: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0032: 00 00 00 00 00 00 00 00  00 00 00 00 00 04 ba 3b 
0048: 93 5a ba 3b 93 5a ba 3b  93 5a 53 00 03 00 00 00 
0064: 2e 2e 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0080: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0096: 00 00 00 00 00 00 00 00  00 00 00 00 00 04 ba 3b 
0112: 93 5a ba 3b 93 5a ba 3b  93 5a 53 00 02 00 00 00 
0128: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0144: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0160: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0176: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0192: 74 65 73 74 00 00 00 00  00 00 00 00 00 00 00 00 
0208: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0224: 00 00 00 00 00 00 00 00  00 00 00 00 00 04 ba 3b 
0240: 93 5a ba 3b 93 5a ba 3b  93 5a 57 00 02 00 00 00 
```
In the dump it can be seen that there's a all-zero directory entry
(`DIR_TERMINATE`) and then our newly-created test directory (74 65 72 74) AFTER
the `DIR_TERMINATE` directory entry. After changing how we were keeping track of
`ROOTFS`'s size, we can see a correct dump:
```
# dump
# dot
0000: 2e 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0016: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0032: 00 00 00 00 00 00 00 00  00 00 00 00 00 04 69 3c 
0048: 93 5a 69 3c 93 5a 69 3c  93 5a 53 00 03 00 00 00 

# dot dot
0064: 2e 2e 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0080: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0096: 00 00 00 00 00 00 00 00  00 00 00 00 00 04 69 3c 
0112: 93 5a 69 3c 93 5a 69 3c  93 5a 53 00 02 00 00 00 

# test
0128: 74 65 73 74 00 00 00 00  00 00 00 00 00 00 00 00 
0144: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0160: 00 00 00 00 00 00 00 00  00 00 00 00 00 04 69 3c 
0176: 93 5a 69 3c 93 5a 69 3c  93 5a 57 00 02 00 00 00

# DIR_TERMINATE
0192: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0208: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0224: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0240: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
```
Notice first four lines is dot, next four lines is dot dot, next four lines is
test, and last four lines is `DIR_TERMINATE`.

After fixing that, we found an infinite loop. After setting some breakpoint
`DPRINT` statements, we found the infinite loop was caused by `fs_cleancwd`. One
of our group members had an in-progress implementation, so until they finished
that we made a "hack" to just return an uncleaned pathname for testing. This
isn't a problem for our testing because we're not testing with `./` and `../`,
so we can test other things reliably and later integrate a properly implemented
`fs_cleancwd` with its own unit tests to confirm correctness.
  
Our "hack:"
```C
// XXX HACK TO KEEP STUB: BEGIN
#ifdef CLEANCWD_TEST

size_t len = strlen(pathname);
char *str = malloc((len + 1) * sizeof(char));
strcpy(str, pathname);
return str;

#else
// XXX HACK TO KEEP STUB: END
```
This allows us to work around a stub and at the time the complex implementation
is properly unit tested, we can remove our preprocessor manipulations.  
  
Our ownership model is that occasionally we can pointing at rootfs' or cwd's
memory, but rootfs and cwd own that memory. In that case that cwd is pointing at
rootfs, rootfs owns that memory over cwd. The result is that we need to make
sure not to free rootfs or cwd in a case where they own they memory but we
don't. This was done to not have to manage multiple states of memory/disk, but
comes with the consequence of needing to check ownership without freeing. We got
the following error:
```
==43==ERROR: AddressSanitizer: heap-use-after-free on address 0x51d000000080 at pc 0x560f51193a8e bp 0x7ffc1ed0e900 sp 0x7ffc1ed0e8f0
READ of size 1 at 0x51d000000080 thread T0
    #0 0x560f51193a8d in TEST_Mkdir /home/fs/app/test.c:228
    #1 0x560f51189d6b in main /home/fs/app/fsshell.c:634
    #2 0x7f8ebadab487  (/usr/lib/libc.so.6+0x27487) (BuildId: 0b707b217b15b106c25fe51df3724b25848310c0)
    #3 0x7f8ebadab54b in __libc_start_main (/usr/lib/libc.so.6+0x2754b) (BuildId: 0b707b217b15b106c25fe51df3724b25848310c0)
    #4 0x560f511893c4 in _start (/home/fs/app/fsshell+0x93c4) (BuildId: a548c44d37aaa28406e5d30f67c0003092eda3b0)
0x51d000000080 is located 0 bytes inside of 2048-byte region [0x51d000000080,0x51d000000880)
freed by thread T0 here:
    #0 0x7f8ebb1c0102 in free /usr/src/debug/gcc/gcc/libsanitizer/asan/asan_malloc_linux.cpp:52
    #1 0x560f5118bb79 in destroy_dirvec /home/fs/app/api.c:247
    #2 0x560f5119bfe8 in fs_setcwd /home/fs/app/mfs.c:441
    #3 0x560f511931fd in TEST_Mkdir /home/fs/app/test.c:202
    #4 0x560f51189d6b in main /home/fs/app/fsshell.c:634
    #5 0x7f8ebadab487  (/usr/lib/libc.so.6+0x27487) (BuildId: 0b707b217b15b106c25fe51df3724b25848310c0)
    #6 0x7f8ebadab54b in __libc_start_main (/usr/lib/libc.so.6+0x2754b) (BuildId: 0b707b217b15b106c25fe51df3724b25848310c0)
    #7 0x560f511893c4 in _start (/home/fs/app/fsshell+0x93c4) (BuildId: a548c44d37aaa28406e5d30f67c0003092eda3b0)
previously allocated by thread T0 here:
    #0 0x7f8ebb1c102a in calloc /usr/src/debug/gcc/gcc/libsanitizer/asan/asan_malloc_linux.cpp:77
    #1 0x560f5118ef00 in init_rootfs /home/fs/app/rootfs.c:174
    #2 0x560f51189eb7 in initFileSystem /home/fs/app/fsInit.c:45
    #3 0x560f51192663 in TEST_Mkdir /home/fs/app/test.c:173
    #4 0x560f51189d6b in main /home/fs/app/fsshell.c:634
    #5 0x7f8ebadab487  (/usr/lib/libc.so.6+0x27487) (BuildId: 0b707b217b15b106c25fe51df3724b25848310c0)
    #6 0x7f8ebadab54b in __libc_start_main (/usr/lib/libc.so.6+0x2754b) (BuildId: 0b707b217b15b106c25fe51df3724b25848310c0)
    #7 0x560f511893c4 in _start (/home/fs/app/fsshell+0x93c4) (BuildId: a548c44d37aaa28406e5d30f67c0003092eda3b0)
SUMMARY: AddressSanitizer: heap-use-after-free /home/fs/app/test.c:228 in TEST_Mkdir
```
Because of the following line in `fs_setcwd`:
```C
// destroy ONLY parent - cwd is now a pointer to child
destroy_dirvec(&pdirvec);
```
We've checked the rootfs or cwd don't own memory in other locations, but there's
a case where `parse_path` can provide rootfs has the parent directory. This case
is where we're freeing rootfs. We'll guard this statement like we did the other
cases, as follows:
```C
// parse_path's parent directory can be rootfs - guard freeing rootfs
if (pdirvec != rootfs) {
	// destroy ONLY parent - cwd is now a pointer to child
	destroy_dirvec(&pdirvec);
}
```


#### `fs_mkdir` Part 3
```C
// new directory has 3 directory entries: dot, dot dot, and
// DIR_TERMINATE.
// xxx we have more size in Chunk from our initial allocation; this
// directory owns that, but initially it doesn't fill it. We have to
// memcpy(2) the initial size of the directory, with the extra size being
// reserved for later.
```

##### Solution
Have the record of the directory vector's size be its actual size on disk - that
way we always know what size buffer to allocate in memory and aren't mixmatching
sizes (and causing the possibility of buffer overflows). Also, the memory buffer
size can simply be read from the directory entry.


#### `fs_mkdir` Part 4
Recall our test goals:
```C
fs_mkdir("/test", 0);
fs_setcwd("/test");
fs_setcwd("/");

fs_mkdir("/test/foo", 0);
fs_setcwd("/test");
fs_setcwd("/test/foo");
fs_setcwd("/");

fs_mkdir("/bar", 0);
fs_setcwd("/bar");
fs_setcwd("/");
```
After many patches and reworks to solidify the design, we finally passed all our
test cases. The patches here *should* apply elsewhere in the filesystem too, so
iteration should only go up from these initial patches. We presented a robust and
common use-case that would critically test our underlying implementation, and we
patched and reworked the issues it brought out.  
  
We were memory dumping at many points, so we're fairly confident our hexdump
matches up, but we can also confirm at this point are on-disk state is as we
expect. Our `ROOTFS`:
```
00A800: 2E 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00A810: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00A820: 00 00 00 00 00 00 00 00  00 00 00 04 F3 38 94 5A | ............ó8Z
00A830: F3 38 94 5A F3 38 94 5A  53 00 04 00 00 08 00 00 | ó8Zó8ZS.......
00A840: 2E 2E 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00A850: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00A860: 00 00 00 00 00 00 00 00  00 00 00 04 F3 38 94 5A | ............ó8Z
00A870: F3 38 94 5A F3 38 94 5A  53 00 02 00 00 08 00 00 | ó8Zó8ZS.......
00A880: 74 65 73 74 00 00 00 00  00 00 00 00 00 00 00 00 | test............
00A890: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00A8A0: 00 00 00 00 00 00 00 00  00 00 00 04 F3 38 94 5A | ............ó8Z
00A8B0: F3 38 94 5A F3 38 94 5A  58 00 02 00 00 02 00 00 | ó8Zó8ZX.......
00A8C0: 62 61 72 00 00 00 00 00  00 00 00 00 00 00 00 00 | bar.............
00A8D0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00A8E0: 00 00 00 00 00 00 00 00  00 00 00 04 F3 38 94 5A | ............ó8Z
00A8F0: F3 38 94 5A F3 38 94 5A  5A 00 02 00 00 02 00 00 | ó8Zó8ZZ.......

00A900: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00A910: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00A920: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00A930: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00A940: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00A950: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00A960: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00A970: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00A980: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00A990: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00A9A0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00A9B0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00A9C0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00A9D0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00A9E0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00A9F0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
```
In this block we can see our dot, dot dot, test, bar, and `DIR_TERMINATE`
directory entries. We also see that the timestamps all match. Let's inspect
those directory entries and jump to them in our hexdump to confirm they're what
we expect on disk. Taking `/test` first, we'll inspect the last 8 bytes to find
its start cluster:
```
58 00 02 00 00 02 00 00
```
Recall that last 8 bytes of our directory entry are as follows (we changed them
to include `reclen`):
```C
WORD start_cluster;			  // 2 bytes
WORD reclen;				  // 2 bytes
DWORD filesize;				  // 4 bytes
```
We calculate:
```
start_cluster:
    58 00   =>  00 58    # little-endian => big-endian
            =>  88       # matches fat

reclen:
    02 00   =>  00 02    # little-endian => big-endian
            =>  2        # dot and dot dot: incorrect

filesize:
    00 02 00 00 =>  00 00 02 00 # little-endian => big-endian
                =>  512 # one block: correct
```
Using our earlier hexdump math, we'll jump to test:
```
test:
    88 + 1 = 89
    89 * 512 = 45568
    => 0xb200
```
```
# 0xb200
00B200: 2E 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00B210: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00B220: 00 00 00 00 00 00 00 00  00 00 00 04 F3 38 94 5A | ............ó8Z
00B230: F3 38 94 5A F3 38 94 5A  58 00 03 00 00 02 00 00 | ó8Zó8ZX.......
00B240: 2E 2E 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00B250: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00B260: 00 00 00 00 00 00 00 00  00 00 00 04 F3 38 94 5A | ............ó8Z
00B270: F3 38 94 5A F3 38 94 5A  53 00 02 00 00 08 00 00 | ó8Zó8ZS.......
00B280: 66 6F 6F 00 00 00 00 00  00 00 00 00 00 00 00 00 | foo.............
00B290: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00B2A0: 00 00 00 00 00 00 00 00  00 00 00 04 F3 38 94 5A | ............ó8Z
00B2B0: F3 38 94 5A F3 38 94 5A  59 00 02 00 00 02 00 00 | ó8Zó8ZY.......
00B2C0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00B2D0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00B2E0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00B2F0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................

00B300: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00B310: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00B320: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00B330: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00B340: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00B350: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00B360: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00B370: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00B380: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00B390: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00B3A0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00B3B0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00B3C0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00B3D0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00B3E0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00B3F0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
```
We see `/test`. We'll inspect `/test/foo`'s last 8 bytes that same as we
did for `/test`:
```
59 00 02 00 00 02 00 00
```
We calculate:
```
start_cluster:
    59 00   =>  00 59    # little-endian => big-endian
            =>  89       # matches fat

reclen:
    02 00   =>  00 02    # little-endian => big-endian
            =>  2        # dot and dot dot: correct

filesize:
    00 02 00 00 =>  00 00 02 00 # little-endian => big-endian
                =>  512 # one block: correct
```
We'll jump to foo with our hexdump math:
```
foo:
    89 + 1 = 90
    90 * 512 = 46080
    => 0xb400
```
```
00B400: 2E 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00B410: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00B420: 00 00 00 00 00 00 00 00  00 00 00 04 F3 38 94 5A | ............ó8Z
00B430: F3 38 94 5A F3 38 94 5A  59 00 02 00 00 02 00 00 | ó8Zó8ZY.......
00B440: 2E 2E 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00B450: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00B460: 00 00 00 00 00 00 00 00  00 00 00 04 F3 38 94 5A | ............ó8Z
00B470: F3 38 94 5A F3 38 94 5A  58 00 02 00 00 02 00 00 | ó8Zó8ZX.......
00B480: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00B490: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00B4A0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00B4B0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00B4C0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00B4D0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00B4E0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00B4F0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................

00B500: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00B510: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00B520: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00B530: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00B540: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00B550: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00B560: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00B570: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00B580: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00B590: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00B5A0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00B5B0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00B5C0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00B5D0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00B5E0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00B5F0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
```
And we see `/test/foo` as we expect it.

##### Takeaway
Everything looks good! Notice though that our record length was correct in our
child's dot entry, but not in its parents copy of it (e.g., `/test: reclen: 2`
and `test: reclen 3`, and same thing with `foo`). That's an easy fix though,
we'll have to make sure to keep those in-sync. Other than that, our hexdump is
as we expect it after completely our test suite. We can expand to even more
robust cases with more stipulations, but the bones should be mostly solid to
expand on at this point.


  
### Implementation
```C
// xxx do we need to write more of the rootfs, or is the rest being in
// an initialized state on disk, but effectively "owned" by the rootfs
// by our FAT OK? 90% sure answer: it's OK.  
```
##### Solution:
It's OK. The FAT records ROOTFS.


```C
// rootfs is always at cluster 0. This is where we start using our cluster
// API (for the VCB and FAT blocks, we used LBA).
// xxx or do we? pretty sure we use ROOT_START in our FAT table to mark
// cluster 0 as the rootfs, and this is correct. But we might still need to
// use LBA here. Recall: our rootfs is bigger than one block at 512 * 32 =
// 32 blocks.
```
##### Solution:
We store everything in the FAT, so we get this from the FAT.

#### `fs_readdir`
Illustration of `readdir` iterator:
```C
// dirp->pdirvec
// dirp->d_reclen = reclen(pdirvec)
// diriteminfo *di;
// while ((di = fs_readdir), di != NULL) {
// iter:
// 	di->

// sol 1:
// (in-mem) pdirvec[0]	// dot
// (in-mem) pdirvec[1]	// dot dot
// (in-mem) pdirvec[2]	// test
// (in-mem) pdirvec[3]	// foo
// (in-mem) pdirvec[4]	// bar
// (in-mem) pdirvec[5].filename[0] == DIR_TERMINATE
// preclen = reclen(pdirvec)
	// load_dir(testdirvec)
	// testdirvec[0]	// dot
	// testdirvec[1]	// dot dot
	// testdirvec[]		// TERM
	// creclen = reclen(testdirvec)
	// free(testdirvec)
// go next to foo
	// load_dir(foo)
	// reclen(foo)
	// free(foo)

// sol 2:
// (in-mem) pdirvec[0]	// dot
// (in-mem) pdirvec[1]	// dot dot
// (in-mem) pdirvec[2]	// test
// (in-mem) pdirvec[3]	// foo
// (in-mem) pdirvec[4]	// bar
// (in-mem) pdirvec[5].filename[0] == DIR_TERMINATE
// preclen = pdirvec[0].reclen	// self
	// creclen = pdirvec[2].reclen	// test
	// creclen = pdirvec[3].reclen	// foo
	// creclen = pdirvec[4].reclen	// bar
	// AT END - pdirvec[5] == DIR_TERMINATE



// parent's reclen
// each child's reclen
// dirp->directory
// dirp->d_reclen = reclen(pdirvec);
```

#### Parent/Child reclen
```C
// XXX
// pdirvec[DOT].reclen = new_reclen
// ppdirvec[pidx].reclen = new_reclen

// child's record length needs to be changed (1) in it's DIRENT in parent
// and (2) in it's dot DIRENT
WORD pcreclen = pdirvec[idx].reclen;
WORD creclen = cdirvec[DOT].reclen;
if (pcrelen != creclen) {
	// something went wrong somewhere else in the call stack (likely this
	// function).
	ERR(MFS_FAILURE, "Record length mismatch");
}

// assign the new record length to both instances of the child's record
// length.
pdirvec[idx].reclen = cdirvec[DOT].reclen = creclen;
```


## Hexdump
### Reading the Hexdump
We need to be able to accurately compare where were expected to write things to
where they actually are written in the Hexdump. For that we need to do some
math. The hexdump increments by 16 bytes each line. *Our* hexdump doesn't
correctly begin until after the drive header. The drive header
is one block, so it should end at 512 bytes. 512 bytes is 0x200. If we look in
our hexdump, we see the drive header's last line is 0x1f0
(496) and then next blocks begins at 0x200 (512) - this is what expect. So we
must subtract one block from every index. Moreover, to find block numbers in
left-hand-size index, we must always divide by 512 bytes.  
  
Applying this to the information we need to obtain (e.g., start of `ROOTFS`), we
see that `ROOTFS` start is located at cluster 83 in our FAT; as such:
```
[DEBUG] fat.c:87: init_fat: FAT cluster key: 82
[DEBUG] fat.c:88: init_fat: FAT cluster value: 65528
[DEBUG] fat.c:89: init_fat: FAT cluster end of file: 82
[DEBUG] fat.c:97: init_fat: FAT cluster key: 83
```
Our FAT (right before `ROOTFS`) stopped at cluster 82, and our `ROOTFS` begins
at cluster 83.  
  
Applying our math, that's `83 + 1 = 84` and `84 * 512 = 43008`, or 0xa800. So we
should fine `ROOTFS`'s dot entry around there in our hexdump. That's not where
we find `ROOTFS` start though, we find it at 0x14a00! That's a problem, we need
to be able to consistently calculate where data should be based on our
implementation (and confirm correctness).  

#### Solution
First, what is the difference between 0x14a00 and 0xa800, to where there's so
many empty blocks there?

We found the issue:
```C
uint64_t lba_pos = (uint64_t)ROOT_START(vcb) + cluster;
uint64_t lba_count = (uint64_t)vcb->sectors_per_cluster;
if (LBAwrite(buf, lba_count, lba_pos) != lba_count) {
	ERR(MFS_FAILURE, "LBA write failure.");
}
```
We never changed our `write_cluster` routine for account for storing the VCB and
FAT in the FAT; we assumed `ROOT_START` was the start, and then were offsetting
a ton of blocks from an already offset start. We can simply this, by allowing
the FAT and freespace to manage all block handling, and instead the offset is
simply zero (freespace keeps track of the correct offset via the FAT). We'll
also add some `DPRINT` statements to confirm this matches our expectations of
the FAT.
 * The FAT is the true source of disk state in our implementation, so we always
   refer to that!

Finally, we see `ROOTFS` start where it should:
```
00A800: 2E 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00A810: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00A820: 00 00 00 00 00 00 00 00  00 00 00 00 00 04 EA 11 | ..............ê.
00A830: 93 5A EA 11 93 5A EA 11  93 5A 53 00 03 00 00 00 | Zê.Zê.ZS.....
00A840: 2E 2E 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00A850: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00A860: 00 00 00 00 00 00 00 00  00 00 00 00 00 04 EA 11 | ..............ê.
00A870: 93 5A EA 11 93 5A EA 11  93 5A 53 00 02 00 00 00 | Zê.Zê.ZS.....
00A880: 74 65 73 74 00 00 00 00  00 00 00 00 00 00 00 00 | test............
00A890: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00A8A0: 00 00 00 00 00 00 00 00  00 00 00 00 00 04 EA 11 | ..............ê.
00A8B0: 93 5A EA 11 93 5A EA 11  93 5A 57 00 02 00 00 00 | Zê.Zê.ZW.....
00A8C0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00A8D0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00A8E0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
00A8F0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 | ................
```
We see the dot entry (2e) at 0xa800; we see dot dot (2e 2e) 64 bytes later; and
we see our newly created test directory another 64 bytes later.  
  
*We can refer to our FAT to consistently find blocks in the hexdump (and confirm
correctness)!*


## Syslog
Since we're the file system, many of our errors go to syslog. We're a core
operating system utility, so this is sensible.  
  
We set up a Dockerfile to have some ergonomicness on macOS development, without
a linux box or virtual machine. It was later found our that a proper syslog is a
nightmare to setup in an archlinux Docker container. systemd is problematic and
not the canonical syslog we were expecting. Anyway, here's a snippet of our
syslog on an open-rc system:
```
Apr 19 16:47:39 gentoo fsshell: Attempted read from free cluster.
```
Yes, that's the error we were looking for too!  
  
SEE: File Allocation Table (FAT): Issues and Resolutions: FAT Global Pointer:
`load_directory` for the bug log of that error  


## Refactoring Our API
We need to change our `VCB`, `FAT`, and `ROOTFS` write routines to allow follow
this API, which caused a ton of breaking changes. In our `init_fat` we carefully
went through the control flow, setting up the FAT for these pre-reserved entries,
so once that was done our freespace API could consistently refer to the FAT from
there on out. Any breaks of the freespace API immediately caused catastrophic
disk corruption, so we had to systematically go through and fix those areas to
follow our API.

After this plan, we can present all disk use through this API (including
`ROOTFS`) - we've covered all cases! All allocations should be able to use our
API (and we can test this specific API in an encapsulated unit without having
different things using their own (e.g., `VCB`, `FAT`, `ROOTFS` had
inconsistency and were using their own procedures).

### `FREE_CLUSTER` Value
// xxx assuming FREE_CLUSTER = 0, this condition can fail if the cluster
// passed is legitimately cluster 0. We could keep it as is, because that
// will always be the VCB (which shouldn't be read and has it's own read
// implementation), or we could change FREE_CLUSTER to a reserved value.

#### Solution
`FREE_CLUSTER` as zero is too much a common value; we set `FREE_CLUSTER` to a
reserved, uncommon value.

#### Repercussions
Although this was supposed to be a drop-in replacement (it should if we have a
hardened API), it was not... Our API proved to be too fragile and make too many
implicit assumptions.  
  
This immediately brought out all the places we needed to harden our API. If our
API is hardened and well-defined, then simple changes to configuration should be
handled gracefully and things should work exactly as before, but with a new
configuration. After this change, we did a lot of work hardening our API to
accomplish that.

##### Goal
We should be able to change our configuration and our API shouldn't be so
brittle that immediately breaks everything - it should work exactly as before,
but with the new configuration.

### `traverse_fat`
```C
// NOTE: `count++` should always be the first guard because we want to mark
// that we've read this FAT cluster even if it points to a stop value.
```

#### Solution
```C
// (1) count should be incremented AFTER we find out we're not on a reserved
// 	   cluster, because we don't count reserved clusters (they're end of 
// 	   chain markers and not actual clusters).
// (2) Postfix on count is correct, because we want to count inclusive. For
// 	   example, if count is 0 and we want to read 1: We read that 1, iterate
// 	   again and invalidate the condition, then return 1.
while (cluster != INVALID_WORD &&
	cluster != FREE_CLUSTER &&
	cluster != RESERVED_CLUSTER &&
	cluster != BAD_SECTOR &&
	cluster < END_OF_FILE &&
	count++ < clusters) {
```

## Miscellaneous
### Of-By-One Errors
There's two choices of how to index the FAT's EOF: XXX

### `dir_append`
```C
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
 * @note The child DIRENT created on the stack is what's assigned to the parent's
 * directory vector when appending (a shallow copy is OK here). The
 * caller is responsible for creating it how they like. This was done to allow
 * the same procedure to be reused for directories and files, and also to make
 * sure there's no clock scew on timestamps (likely nanoseconds, but that's
 * still an inconsistency).
 */
```

### Flags in High-Level (`b_io`) or in Low-Level (`mfs`)
#### High-Level
**Pros:**
 * Easier to implement because we just guard in read/write on the flag.
**Cons:**
 * Inconsistent with API and is a thin wrapper.
 * attr `BYTE` goes rarely used (but we don't have to bit-wise OR and break our
   attr - **major pro for high-level**).
#### Low-Level
**Pros:**
 * Baked into the filesystem and not a thin wrapper.
  * This means that flags can be applied more generically to more things. It
    also requires more bookkeeping that can potentially be offloaded in the
    actual read/write calls (**pro for high-level**).
 * High-level can refer to the low-level.
**Cons:**
 * Mixing with attr `BYTE` would be a nightmare - it's became the isDir/isFile
   `BYTE` with some extra information.
    * This can be fixed by changing the `DIR_ATTR` byte (and other MFS bytes) to
      not interfere with Linux flag API.
 * Triggers a refactor and requires more bookkeeping.

#### Solution
Based on the above factors, the sensible design decision is to plan the
low-level API around the easy incorporation of flags (to avoid churn), but
implement the flags in the high-level. After that, a decision can be made on if
they need to be moved to the low-level. Since we've planned for that, it should
introduce minor changes and be easy to pivot.

### Macro Precedence
We wrapper our macro parameters in parenthesis (in the expression) to avoid
unwanted operator precedence. We want our parameters to always expand into the
exact parameter and not cause weird issues where they expand into something
unexpected (i.e., not the exact parameter).

### `dirent.h`
We named our directory entry header file `dirent.h` to take heavy inspiration
from POSIX/Linux naming conventions. At some point in the project we realized a
slight oversight in being *too* inspired:
```C
// mfs.h
#include <dirent.h>
#define FT_REGFILE DT_REG
#define FT_DIRECTORY DT_DIR
#define FT_LINK DT_LNK
```
Angle-brackets... Is that a system library included? Sure enough,
`/usr/include/dirent.h` is on a Linux system. The
Linux system header was included, and we named ours the same!
```C
// /usr/include/dirent.h
/*
 *	POSIX Standard: 5.1.2 Directory Operations	<dirent.h>
 */

#ifndef	_DIRENT_H
#define	_DIRENT_H	1
```
```C
// dirent.h
#ifndef _DIRENT_H
#define _DIRENT_H
```
It's suprising we didn't have more problems up until this point, though maybe we
lucked out on the ordering of things. Anyway, our initial solution:
```bash
sed -i 's/DIRENT/DE/g' *.c
sed -i 's/DIRENT/DE/g' *.h
sed -i 's/dirent/de/g' *.c
sed -i 's/dirent/de/g' *.h
```
And deal with what the entails...  
  
After looking at the Linux `dirent.h` system header, we don't redefine
our/Linux's `DIRENT` struct (or anything else), so for a temporary solution we
just:
```bash
sed -i 's/"dirent.h"/"mydirent.h"/' *.c
sed -i 's/"dirent.h"/"mydirent.h"/' *.h
```
And then we'll change our `#ifndef` guards too. That should prevent any
inconsistency with the headers includes (the major problem). We'll decide if we
want to change the name of our struct at a later point.


### Testing Commands (and Matching Linux)
#### Linux Output
```bash
$ cp CMakeLists.txt
cp: missing destination file operand after 'CMakeLists.txt'
```
```bash
$ mv CMakeLists.txt
mv: missing destination file operand after 'CMakeLists.txt'
Try 'mv --help' for more information.
```

### `b_io`
```C
/**
 * If we perform a fh_ operation, there's a chance that DIRENT* is reallocated
 * to resize for the newly added file. This invalidates PathInfo's DIRENT*,
 * because it still points to the old DIRENT* (before the reallocation). This
 * function is an internal b_io helper function to be called after EVERY fh_
 * operation. It revalidates PathInfo's DIRENT* after a potential reallocation
 * of DIRENT* by fh_. The reason this function is internal to b_io is because
 * this pertains exclusively to b_io's b_fcb; elsewhere, in the MFS API that
 * b_io uses, MFS handles its own invalidated pointers accordingly. This is
 * intended to be a no-op if the pointers don't need to be revalidated, although
 * we pay the price of the stack frame and check. Regardless, this should still be
 * called after EVERY fh_ operation - it will simply do nothing if there's no
 * revalidation that needs to be done.
 */
int revalidate_path_info(PathInfo *pi, DIRENT **de) {
	// PathInfo has to be valid for us to validate it.
	if (pi == NULL) {
		ERR(MFS_FAILURE, "PathInfo is NULL");
	}
	// DIRENT has to be valid for us to update PathInfo's copy of DIRENT*.
	if (de == NULL || *de == NULL) {
		ERR(MFS_FAILURE, "DIRENT is NULL");
	}
	if (&pi->parent_dir[pi->index] != *de) {
		*de = &pi->parent_dir[pi->index];
	}
	return MFS_SUCCESS;
}
```
#### Solution
```C
/**
 * @struct b_inode
 * Our simplified, less robust version on an inode for an open file handle. We
 * store the parent's start_cluster and our file handle's index into the parent
 * in this structure. This is so modifications can occur to the directory
 * between open calls, and we don't hold stale references if that occurs. Our
 * directories can thus be resized under our nose without invalidating our
 * pointers (since we hold a static reference to disk state). The limitation of
 * this design, however, is if a directory is deleted, or trimmed of DIR_UNSED,
 * then our static reference is invalidated. Our solution to that problem would
 * be to maintain a simple update table of our inodes, so we can refer to that
 * to find if our state has been invalidated (and redirect to the lookup table).
 * For now though, we assume that start_cluster and index are never invalidated;
 * if they are, then our file handle is invalidated and should no longer be
 * used. Operations such as fs_rmdir and dir_trim (anything that touches
 * start_cluster or index) are the cases that invalidate this file handle.
 *
 * @remark The alternative to this is to never hold a reference at all, and
 * simply write the directory to disk after every call of b_io. This solution
 * also avoids an invalidated reference in the above stated limitations.
 * However, we opt against that solution to avoid repetitive disk syncs between
 * I/O operations. The solution we'd opt for instead to address these
 * limitations is to maintain a lookup table of inodes that's updated on
 * invalidating operations.
 *
 * @var WORD start_cluster The start cluster of the parent directory this file handle
 * belongs to.
 * @var int index The index into the parent of this file handle.
 */
typedef struct b_inode {
	WORD start_cluster;
	int index;
} b_inode;
```
```
// Kat: XXX IIUC, Since we support 'touch': If we touch a file and put nothing
// in the buffer, it will always be NULL in this case. SO, NULL is OK,
// and we only write/free if it's not NULL.
```
#### Solution
```
// Tyler: XXX ANSWER: NULL is never OK for our buf because even in the case of
// 'touch' we initialize our in-memory buffer. NULL buf means completely
// invalid state.
```
