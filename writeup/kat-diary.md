## Error Handling
Designed an error macro that can be used as a return function for errors
throughout the project.  
**Example:**
```C
// Will print "Reason for failure" to stdout and return EXIT_FAILURE's return
// code.
error(EXIT_FAILURE, "Reason for failure");
```

## FAT Design
A FAT16 directory entry is a 32 byte structure that contains the necessary
metadata for the FAT filesystem. Deciding how to design that structure based on
the FAT specification was a critical design decision. At first, it seemed 
intuitive to design FAT_dirent as an array of bytes, but that was also 
unintuitive to work with. The FAT specification is very clear of the ordering of
a directory entry. An alternative solution is use a struct, but there needs to
be a guarantee that the struct follows the exact memory layout. According to 
15.6 of the GNU C Language Manual this can be accomplish by instructing the
compiler to pack the struct with an attribute. Since we're using GCC, the design
of the FAT_dirent was decided to be a struct, with the packed attribute.

Certain fields of the FAT directory entry are not necessarily needed (as they
pertain to Microsoft(R)), but they're still in the specification. Of course,
they will be included to follow the specification, but they should still be
initialized to a known value - to avoid initialization errors. Given those
entries are two bytes wide (uint8_t), the maximum value for a uint8_t was
chosen. A macro was made for that value to be consistent.

## Packing FAT Time
Packing FAT time from UNIX time, was *not suprisingly* very weird. Essentially
what we needed to do, was take each part of a broken down tm struct and shift
that value over into the packed FAT time - starting with the high end of the
uint16_t first, so that everything can just be shifted over without impacting
the other bits. Other than that, it was relatively straight-forward. The major
oversight is that Microsoft(R) uses 1980 for FAT time, and not 1970 like UNIX
epoch time nor 1900 like tm_year; that had to be accounted for.

# April 18th
## Invalid Read Access in free_commit
I was setting up a test for ParsePath, using our new init routines for TEST. Well,
when I did this, and I went to `make run`, there was an invalid read in free_commit.
Looking at asan, it said it was coming from the init routine -> write_rootfs.
When it calls free_commit, it passes in the address of the chunk it creates. I also
know that the size from chunk is what tells free_commit how far to iterate. So
my immediate thought was that my while loop was set up incorrectly. But, we have
rootsize printed, so I knew that it was 4, and when I take asan off to allow
the iteration to finish, it iterates 4 times. So, then I was like, "well, 
our memory isn't allocating properly then, or size is wrong." Yeah, that meant
walking all the way back up our TYPES and MACROS to make sure everything was working
as intended --- they were :). 
So, what now? Well, rootsize is 4, and it gets it from vcb->rootdirs, which is 4.
But recall that this is our LIMIT, not our ACTUAL. Check the debug print of
write_rootfs, and you'll see that it is only doing THREE, not four! This is why,
when it is passed into free_commit, we have an invalid read. Changed that to dynamically
call based on write_rootfs' allocation, and we had no more invalid reads (there). :)

After discussing this update with Tyler, he said he had already fixed this... Turns out,
I had an old `myfs`, which was the actual reason I was accessing invalid memory.
We found this out by looking at our initfat routine and ensuring it was properly
allocating `ROOT_SIZE` amount. Then, I went back to my branch and created a new
myfs and the problem went away. :'D

# April 19th
## strtok_r in path.c
Since we changed our api to use a const path rather than a path, we needed to
create a stack copy of it. This is because, according to man strtok_r, the
first argument (path) is modified in place, no matter what... So it kinda defeats
the purpose of const haha. I created a stack copy of it and will confirm with
my group if this is the desired result. -> Yes, this is.

## fs_cleancwd
Well, after consulting with my team, they wanted me to finish fs_cleancwd. That
ended up taking *all day*. Lets break it down.
I already had the skeleton code for it from a few days ago. I implemented what 
was said in class: parse it into a vector, use a stack to get
the actually useful information, and then build the clean cwd from that stack.
That was plenty to get a great start going for this function.
Well, it ended up being much more complicated than on first glance. :D
I am going to try and recount everything...
First, I needed to check for when `/`, `.`, or `..` is passed in. This can be
immediately returned. This is because we are going to always call cleancwd if
cd is called, and we want to keep that error checking buttoned away in the function.
- Thissss immediately caused issues, that I would later find out, much later.
Why you may ask? Well, don't use strncmp, use strcmp! :) Cause, if you `strncmp`,
it will just check the first index. Oh, the first index was `/`? Great! Here's
root in return! ^.^ But, Tyler's hand rolled test suite made this a lot easier
to find out. :)
- Here, I am not malloc'ing. This could cause issues later down the line when
we create a destructor for this function. We need to make sure we check that
the function actually allocated something before free'ing it in this case.
Then, I had some indexing issues. When I first wrote it, I thought the while loops
should be `idx <= n`, but that was a critical oversight. It's `idx < n` because
we go one past n in our stack (n++ always happens if added to stack).
An efficiency point was to have it immediately return out if the clean'd cwd
was `/`, `.`, or `..`.
I added a check for if pathname is `NULL`.
I found this amazing new C lib function, "alloca". It handles stack allocation
and deallocation for you. Neat! So, I used that here, too.
Another issue I ran into was our ownership/parameter policy. We decided to switch
to a const char *pathname, so I had half the function returning the pathname
to the parameter and half not; I just needed to get my ducks in a row and fix
it all to one ownership policy.
DPRINT and the TEST_CleanCWD suite was SO useful. I was pretty much able to find
every bug within a matter of 30 minutes (okay one took an hour) with this method.
And I mean, see the issue, figure out whats going on, and have a solution all
within 30mins or less. Sometimes in seconds. SWEET.
For example, I had my test suite wrongly checking the path size against the clean size:
it was actually checking path size against itself, which was not intended.
OR, it helped me catch the strncmp vs strcmp from earlier, because suddenly none
of my DPRINT msgs from fs_cleancwd was printing (this was the one that took the
longest to figure out... haha). This was because it was exiting out
everytime saying HERE I GIVE YOU ROOT :D and that combined with the incorrect
size checking, my tests were telling me it was correct.. lol...
When I tested `/`: check for `/`, `.`, `..` was needed
When I tested `/test`: I found out my result was full of garbage at the end of it.
I kept pondering over that, losing my mind. And then it was having invalid reads,
and I was like, HOW? I AM JUST CALLING PRINT(RESULT)? Well, you know, if you do that,
it expects result to be null terminated. :) Yeah, finally realizing that, I decided
not to print result every iteration and use other means to figure out if I am
iterating through that part correctly.
When I tested `.` & `..`: worked because of fix from `/`.
When I tested `/this/is/a/test`: I realized I wasn't handling the `/` concatenation
at the final loop correctly. I needed to allocate enough memory not JUST for the
lens of the strings in the stack, but ALSO for the number of `/`'s added, AND
for the final `\0`. Took a little bit of thought, but I got it working. I also
decided on how/when to put slashes, because you can do it after or before the new
directory is concatenated onto it.
- This also showed an error in my test suite. I was only checking if the returned
string was EXACTLY the same size. Spoke to Tyler, and he said we want to have
the slash before and after the path every time (except our obvious 3 children),
so I needed to revamp the test suite. I also didn't like copy and pasting 
everytime I needed to do a new test. So, I made it into a reusable function.
- Here I had two roads: do a nasty if/else condition for each possible path
setup (3 children, if the path has `/` in front, `/` behind, both, neither, etc).
Yeah, you can see how nasty that is not only to code but for someone else to
have to read. Normally, I would think that's the way, because you cannot know
what the final result it. WELL, IT'S MY TEST SUITE AND I KNOW WHAT THE FINAL 
RESULT IS, DANGIT! So, I made an `expected` variable, that you just pass in with
every function call. There's still some minimal copy and paste, but we don't have
time to script it right now :'D...

# April 20th
## Parse Path validation
First, we `fs_mkdir(/test)` in a new filesystem. Parse path successfully
deduces that this doesn't exist yet:

```bash
[TEST] test.c:382: try_reclen: Trying fs_mkdir(/test)...
[DEBUG] mfs.c:167: fs_mkdir: PARSE_PATH_CHECK entered
[DEBUG] path.c:122: parse_path: start_dir is rootfs
[DEBUG] path.c:149: parse_path: token1: test
[DEBUG] path.c:40: find_in_directory: dir is rootfs
[DEBUG] path.c:43: find_in_directory: dir is cwd
[DEBUG] path.c:47: find_in_directory: Looking for filename: test
[DEBUG] path.c:51: find_in_directory: Current filename: .
[DEBUG] path.c:51: find_in_directory: Current filename: ..
[DEBUG] path.c:65: find_in_directory: Filename not found: test
[DEBUG] path.c:155: parse_path: idx: -2
```

Then, we `fs_mkdir(/test/foo)`. Parse path successfully finds /test and correctly
deduces that `foo` does not exist yet.

```bash
[TEST] test.c:382: try_reclen: Trying fs_mkdir(/test/foo)...
[DEBUG] mfs.c:167: fs_mkdir: PARSE_PATH_CHECK entered
[DEBUG] path.c:122: parse_path: start_dir is rootfs
[DEBUG] path.c:149: parse_path: token1: test
[DEBUG] path.c:40: find_in_directory: dir is rootfs
[DEBUG] path.c:43: find_in_directory: dir is cwd
[DEBUG] path.c:47: find_in_directory: Looking for filename: test
[DEBUG] path.c:51: find_in_directory: Current filename: .
[DEBUG] path.c:51: find_in_directory: Current filename: ..
[DEBUG] path.c:51: find_in_directory: Current filename: test
[DEBUG] path.c:59: find_in_directory: Found filename match: test
[DEBUG] path.c:155: parse_path: idx: 2
[DEBUG] path.c:165: parse_path: token2: foo
[DEBUG] path.c:178: parse_path: Attempting to load_directory index: 2
[DEBUG] path.c:80: load_directory: dir_entry DUMP:
0000u: 74 65 73 74 00 00 00 00  00 00 00 00 00 00 00 00 
0010u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0020u: 00 00 00 00 00 00 00 00  00 00 00 04 0f 66 94 5a 
0030u: 0f 66 94 5a 0f 66 94 5a  58 00 02 00 00 02 00 00 
[DEBUG] api.c:79: traverse_fat: END_OF_FILE: 65528
[DEBUG] api.c:80: traverse_fat: cluster: 88
[DEBUG] api.c:81: traverse_fat: value: 65526
[DEBUG] api.c:84: traverse_fat: Callback: Entered
[DEBUG] api.c:123: read_cluster: lba_pos: 88
[DEBUG] api.c:126: read_cluster: lba_count: 1
[DEBUG] api.c:88: traverse_fat: Callback: Exited
[DEBUG] api.c:91: traverse_fat: next cluster: 65526
[DEBUG] path.c:47: find_in_directory: Looking for filename: foo
[DEBUG] path.c:51: find_in_directory: Current filename: .
[DEBUG] path.c:51: find_in_directory: Current filename: ..
[DEBUG] path.c:65: find_in_directory: Filename not found: foo
[DEBUG] path.c:155: parse_path: idx: -2
```

Of specific note here, we can see in the dir_entry DUMP for `/test`:
`0000u: 74 65 73 74` => to ASCII => `t e s t`.

Then, we `fs_mkdir(/test/foo/bar)`. Parse path again correctly finds `/test`, 
`/test/foo`, and deduces that `bar` DNE.

```bash
[TEST] test.c:382: try_reclen: Trying fs_mkdir(/test/foo/bar)...
[DEBUG] mfs.c:167: fs_mkdir: PARSE_PATH_CHECK entered
[DEBUG] path.c:122: parse_path: start_dir is rootfs
[DEBUG] path.c:149: parse_path: token1: test
[DEBUG] path.c:40: find_in_directory: dir is rootfs
[DEBUG] path.c:43: find_in_directory: dir is cwd
[DEBUG] path.c:47: find_in_directory: Looking for filename: test
[DEBUG] path.c:51: find_in_directory: Current filename: .
[DEBUG] path.c:51: find_in_directory: Current filename: ..
[DEBUG] path.c:51: find_in_directory: Current filename: test
[DEBUG] path.c:59: find_in_directory: Found filename match: test
[DEBUG] path.c:155: parse_path: idx: 2
[DEBUG] path.c:165: parse_path: token2: foo
[DEBUG] path.c:178: parse_path: Attempting to load_directory index: 2
[DEBUG] path.c:80: load_directory: dir_entry DUMP:
0000u: 74 65 73 74 00 00 00 00  00 00 00 00 00 00 00 00 
0010u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0020u: 00 00 00 00 00 00 00 00  00 00 00 04 0f 66 94 5a 
0030u: 0f 66 94 5a 0f 66 94 5a  58 00 02 00 00 02 00 00 
[DEBUG] api.c:79: traverse_fat: END_OF_FILE: 65528
[DEBUG] api.c:80: traverse_fat: cluster: 88
[DEBUG] api.c:81: traverse_fat: value: 65526
[DEBUG] api.c:84: traverse_fat: Callback: Entered
[DEBUG] api.c:123: read_cluster: lba_pos: 88
[DEBUG] api.c:126: read_cluster: lba_count: 1
[DEBUG] api.c:88: traverse_fat: Callback: Exited
[DEBUG] api.c:91: traverse_fat: next cluster: 65526
[DEBUG] path.c:47: find_in_directory: Looking for filename: foo
[DEBUG] path.c:51: find_in_directory: Current filename: .
[DEBUG] path.c:51: find_in_directory: Current filename: ..
[DEBUG] path.c:51: find_in_directory: Current filename: foo
[DEBUG] path.c:59: find_in_directory: Found filename match: foo
[DEBUG] path.c:155: parse_path: idx: 2
[DEBUG] path.c:165: parse_path: token2: bar
[DEBUG] path.c:178: parse_path: Attempting to load_directory index: 2
[DEBUG] path.c:80: load_directory: dir_entry DUMP:
0000u: 66 6f 6f 00 00 00 00 00  00 00 00 00 00 00 00 00 
0010u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0020u: 00 00 00 00 00 00 00 00  00 00 00 04 0f 66 94 5a 
0030u: 0f 66 94 5a 0f 66 94 5a  59 00 02 00 00 02 00 00 
[DEBUG] api.c:79: traverse_fat: END_OF_FILE: 65528
[DEBUG] api.c:80: traverse_fat: cluster: 89
[DEBUG] api.c:81: traverse_fat: value: 65526
[DEBUG] api.c:84: traverse_fat: Callback: Entered
[DEBUG] api.c:123: read_cluster: lba_pos: 89
[DEBUG] api.c:126: read_cluster: lba_count: 1
[DEBUG] api.c:88: traverse_fat: Callback: Exited
[DEBUG] api.c:91: traverse_fat: next cluster: 65526
[DEBUG] path.c:47: find_in_directory: Looking for filename: bar
[DEBUG] path.c:51: find_in_directory: Current filename: .
[DEBUG] path.c:51: find_in_directory: Current filename: ..
[DEBUG] path.c:65: find_in_directory: Filename not found: bar
[DEBUG] path.c:155: parse_path: idx: -2
```

Of particular note, on the second hex dump, we see:
`000u: 66 6f 6f` => to ASCII => `f o o`

## dir_append => inc reclen in parent dir
Tyler assigned me the task of fixing `reclen`.
The issue:
When we append a dir, we are not updating the parent's reclen count.
Example:
I made directories `/test/foo`.
Here we see test BEFORE foo is appended:
```bash
[TEST] test.c:399: try_reclen: Trying fs_opendir(/test)...
[DEBUG] path.c:122: parse_path: start_dir is rootfs
[DEBUG] path.c:149: parse_path: token1: test
[DEBUG] path.c:40: find_in_directory: dir is rootfs
[DEBUG] path.c:43: find_in_directory: dir is cwd
[DEBUG] path.c:47: find_in_directory: Looking for filename: test
[DEBUG] path.c:51: find_in_directory: Current filename: .
[DEBUG] path.c:51: find_in_directory: Current filename: ..
[DEBUG] path.c:51: find_in_directory: Current filename: test
[DEBUG] path.c:59: find_in_directory: Found filename match: test
[DEBUG] path.c:155: parse_path: idx: 2
[DEBUG] path.c:158: parse_path: Found last component of path: test
[DEBUG] path.c:40: find_in_directory: dir is rootfs
[DEBUG] path.c:43: find_in_directory: dir is cwd
[DEBUG] path.c:47: find_in_directory: Looking for filename: test
[DEBUG] path.c:51: find_in_directory: Current filename: .
[DEBUG] path.c:51: find_in_directory: Current filename: ..
[DEBUG] path.c:51: find_in_directory: Current filename: test
[DEBUG] path.c:59: find_in_directory: Found filename match: test
[DEBUG] path.c:80: load_directory: dir_entry DUMP:
0000u: 74 65 73 74 00 00 00 00  00 00 00 00 00 00 00 00 
0010u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0020u: 00 00 00 00 00 00 00 00  00 00 00 04 62 1a 95 5a 
0030u: 62 1a 95 5a 62 1a 95 5a  58 00 02 00 00 02 00 00
```
At 0030u, in the last 8 bytes we have reclen: `02 00` -> `00 02` (-> means
convert from little endian to big endian). Which is correct: `.` and `..`.

However, when we append `foo`, there is incorrect behavior. We see `TEST`'s dot 
entry has reclen = 3. This is correct, and can be see on line 0030u at byte
11 like before.

```bash
[DEBUG] freespace.c:57: write_data_helper: ctx->data DUMP:
0000u: 2e 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0010u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0020u: 00 00 00 00 00 00 00 00  00 00 00 04 62 1a 95 5a 
0030u: 62 1a 95 5a 62 1a 95 5a  58 00 03 00 00 02 00 00 
0040u: 2e 2e 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0050u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0060u: 00 00 00 00 00 00 00 00  00 00 00 04 62 1a 95 5a 
0070u: 62 1a 95 5a 62 1a 95 5a  53 00 02 00 00 08 00 00 
0080u: 66 6f 6f 00 00 00 00 00  00 00 00 00 00 00 00 00 
0090u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
00a0u: 00 00 00 00 00 00 00 00  00 00 00 04 62 1a 95 5a 
00b0u: 62 1a 95 5a 62 1a 95 5a  59 00 02 00 00 02 00 00 
00c0u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
00d0u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
00e0u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
00f0u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0100u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0110u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0120u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0130u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0140u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0150u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0160u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0170u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0180u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0190u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
01a0u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
01b0u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
01c0u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
01d0u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
01e0u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
01f0u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
```
However, when we continue down the call stack, we print `TEST` after foo
is added:

```bash
[TEST] test.c:399: try_reclen: Trying fs_opendir(/test/foo)...
[DEBUG] path.c:122: parse_path: start_dir is rootfs
[DEBUG] path.c:149: parse_path: token1: test
[DEBUG] path.c:40: find_in_directory: dir is rootfs
[DEBUG] path.c:43: find_in_directory: dir is cwd
[DEBUG] path.c:47: find_in_directory: Looking for filename: test
[DEBUG] path.c:51: find_in_directory: Current filename: .
[DEBUG] path.c:51: find_in_directory: Current filename: ..
[DEBUG] path.c:51: find_in_directory: Current filename: test
[DEBUG] path.c:59: find_in_directory: Found filename match: test
[DEBUG] path.c:155: parse_path: idx: 2
[DEBUG] path.c:165: parse_path: token2: foo
[DEBUG] path.c:178: parse_path: Attempting to load_directory index: 2
[DEBUG] path.c:80: load_directory: dir_entry DUMP:
0000u: 74 65 73 74 00 00 00 00  00 00 00 00 00 00 00 00 
0010u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0020u: 00 00 00 00 00 00 00 00  00 00 00 04 62 1a 95 5a 
0030u: 62 1a 95 5a 62 1a 95 5a  58 00 02 00 00 02 00 00 
[DEBUG] api.c:79: traverse_fat: END_OF_FILE: 65528
```
We just opened `/test/foo`, and upon `dir_entry DUMP`, we see that it has
a reclen of `02`. *This is wrong*.

### The problem
When we are appending a new dir, we do not update the parent directory's reclen,
only the `.`'s reclen. This is a copy and not the original directory that is
actually getting updated.

### The solution
There were several different ways we could have gone. We thought about removing
`reclen` from our structure and dynamically calling a function that would linearly
search and deduce it at run time. This felt wildly inefficient, and could lead
to incredibly slow run times with large systems, so we tried to think of other
ways first.
Well, we knew PARSE_PATH_CHECK also had this information, and could potentially be
refactored to provide it (i.e., keeping track of the grandparent directory
and passing it down). But, that also seemed like a headache.
Well, we figured out that we were going to have to write the data back to disk
no matter what here. And we knew we could load in a directory, as would have
been the plan with the first solution (except, you know, it would load in every
dir until it finds it.. :D). So, we looked for places that have the grandparents
information already. If we have the grandparents information, we could load *only*
the grandparent, and skip needless caclulations. Well, we realized... WE DO!
It's in pdirvec[DOT_DOT]!
So, Tyler and I brainstormed the helper routine together, and I added debugging
statements and tested it to get it to work.

### Issues and Resolutions of dir_update()
When we update the gparent's `reclen`, I noticed something off.
In our code:

```c
DPRINT("pptr[idx].reclen before: %d.", pptr[idx].reclen);
DPRINT("self.reclen before: %d.", self.reclen);
pptr[idx].reclen = self.reclen;
DPRINT("pptr[idx].reclen after: %d.", pptr[idx].reclen);
DPRINT("self.reclen after: %d.", self.reclen);
```

And in our output:

```bash
[DEBUG] mfs.c:131: dir_update: pptr[idx].reclen before: 3.
[DEBUG] mfs.c:132: dir_update: self.reclen before: 3.
[DEBUG] mfs.c:134: dir_update: pptr[idx].reclen after: 3.
[DEBUG] mfs.c:135: dir_update: self.reclen after: 3.
```

If pptr[idx] is our grandparent, how is it 3 already? A confirmation run showed
that it definitely *isn't* 3 on disk. So what's going on?

Well, the issue wasn't clear at all at first. We're passing in the `DOT_DOT`:
`dir_update(pdirvec, pdirvec[DOT_DOT], cname);`, and we're finding it:
`idx = find_in_directory(pptr, self.filename);`, and we're writing it:
`ret = write_data(parent_cluster, pptr, INVALID_WORD)`. Well, are we writing it?
After spending some time looking through write_data, traverse_fat, and the debug
output, I determined that was not the issue, and I was stumped again. 

Well, the issue is probably obvious, but it wasn't to me. Not at first. Notice that in:
`idx = find_in_directory(pptr, self.filename);` we are passing in self.filename.
But what is self? Self is cdirvec[DOT]...
`[DEBUG] mfs.c:119: dir_update: self.filename: ".".` :) Well now that isn't
going to work, now is it... We are looking for the ACTUAL file in the grandparent,
not a `.`.
So, a quick signature change to include cname (as dir_append has the needed Context
structure with this info), and we are back in business:
`[DEBUG] mfs.c:120: dir_update: cname: "test".`; we know this worked because later
in the call stack, when `parse_path` calls `find_in_directory` on `test`, it
actually has the updated `reclen` now!
```bash
[DEBUG] path.c:64: find_in_directory: Found filename match: test
[DEBUG] path.c:85: load_directory: dir_entry DUMP:
0000u: 74 65 73 74 00 00 00 00  00 00 00 00 00 00 00 00 
0010u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0020u: 00 00 00 00 00 00 00 00  00 00 00 04 84 94 95 5a 
0030u: 84 94 95 5a 84 94 95 5a  53 00 03 00 00 08 00 00 # RECLEN UPDATE 02 -> 03
```

# FIXING B_IO.C
## B_EXIT()
We have `b_init()`, which controls the global function for it. We determined
we should also have `b_exit()` to turn it off.

## IMPROPER DESTRUCTOR
While testing b_io functions, I ran across an issue with `destroy_file_info`.
It was segfaulting upon `destroy_file_info(&fcbArray[fd].fi`. 
```c
[TEST] test.c:908: TEST_B_io: Trying to close 0.
[DEBUG] b_io.c:337: b_close: fcbArray[0].fi was valid.
AddressSanitizer:DEADLYSIGNAL
=================================================================
[1m[31m==48==ERROR: AddressSanitizer: SEGV on unknown address 0xffffffffffffffee (pc 0x7f49f09852c9 bp 0x7ffd74fa2c50 sp 0x7ffd74fa2c10 T0)
[1m[0m==48==The signal is caused by a WRITE memory access.
    #0 0x7f49f09852c9 in bool __sanitizer::atomic_compare_exchange_strong<__sanitizer::atomic_uint8_t>(__sanitizer::atomic_uint8_t volatile*, __sanitizer::atomic_uint8_t::Type*, __sanitizer::atomic_uint8_t::Type, __sanitizer::memory_order) /usr/src/debug/gcc/gcc/libsanitizer/sanitizer_common/sanitizer_atomic_clang.h:81
    #1 0x7f49f09852c9 in __asan::Allocator::AtomicallySetQuarantineFlagIfAllocated(__asan::AsanChunk*, void*, __sanitizer::BufferedStackTrace*) /usr/src/debug/gcc/gcc/libsanitizer/asan/asan_allocator.cpp:668
    #2 0x7f49f09852c9 in __asan::Allocator::Deallocate(void*, unsigned long, unsigned long, __sanitizer::BufferedStackTrace*, __asan::AllocType) /usr/src/debug/gcc/gcc/libsanitizer/asan/asan_allocator.cpp:724
    #3 0x7f49f0a3f0bf in free /usr/src/debug/gcc/gcc/libsanitizer/asan/asan_malloc_linux.cpp:53
    #4 0x55f547734ecd in destroy_file_info /home/fs/app/mfs.c:1185
    #5 0x55f547737243 in b_close /home/fs/app/b_io.c:387
    #6 0x55f547721535 in try_b_io_close /home/fs/app/test.c:877
    #7 0x55f547721aaf in TEST_B_io /home/fs/app/test.c:910
    #8 0x55f54770cd83 in main /home/fs/app/fsshell.c:640
    #9 0x7f49f062a487  (/usr/lib/libc.so.6+0x27487) (BuildId: d056ce83eebe65ce7e52ecfa5af5363e4863d283)
    #10 0x7f49f062a54b in __libc_start_main (/usr/lib/libc.so.6+0x2754b) (BuildId: d056ce83eebe65ce7e52ecfa5af5363e4863d283)
    #11 0x55f54770c3e4 in _start (/home/fs/app/fsshell+0xf3e4) (BuildId: dea69d3e7ac2070b5d5dcde7ad2adfa38afae8d3)

AddressSanitizer can not provide additional info.
SUMMARY: AddressSanitizer: SEGV /usr/src/debug/gcc/gcc/libsanitizer/sanitizer_common/sanitizer_atomic_clang.h:81 in bool __sanitizer::atomic_compare_exchange_strong<__sanitizer::atomic_uint8_t>(__sanitizer::atomic_uint8_t volatile*, __sanitizer::atomic_uint8_t::Type*, __sanitizer::atomic_uint8_t::Type, __sanitizer::memory_order)
==48==ABORTING
make: *** [Makefile:71: run] Error 1
```

I thought that, if it is segfaulting there, we must be (1) incorrectly free'ing
the pointer (i.e., use `*` instead of `**`) or (2) we are losing the pointer
somewhere (i.e., shallow copy, replacing it somewhere, etc.). In this scenario,
(2) was much more likely, because we have had a lot of API changes with our
ownership policies since we started, therefore, things have been slipping
through the crack (plus, Tyler is really good about correctly free'ing 
pointers).

So, I printed what address `file_info` was: 
`DPRINT("freeing: %p\n", (void *)*file_info);`.

This revealed:
`[DEBUG] mfs.c:1203: destroy_file_info: freeing: 0xfffffffffffffffe`.
Well, what is 0xfffffffffffffffe? Translating from hex to decimal, we see that
it is `-2`. Ahah! Somewhere in our callstack, we are setting our file_info to be
`-2`.

So, I first checked `types.h` to see what could be doing that. Well, `ROOT_INDEX`
is set to -2, but after grep failed to show that anywhere in the functions
we were using, it was back to the drawing board. Well, that made me think, why
try to look for any possible place, when I should just be looking in the function
that I am using and seeing what it calls? So, starting in `b_open`, I looked
down the call stack to find `b_getFCB`. Inside here, we see this:
```C
for (int i = 0; i < MAXFCBS; i++) {
	if (fcbArray[i].fi == NULL) {
		fcbArray[i].fi =
			(fileInfo *)-2; // used but not assigned
		return i; // Not thread safe but okay for this project
	}
}
```
Ah! There we are. We set all `fcbArray[i].fi` to a sentinel value, and guess
what, it's -2. So, after creating a type for it: `FI_UNINITIALIZED`, and assigning
it there and also checking for it in our destructor, we successfully pass the
destructor check. Phew!

## B_OPEN NOT REPORTING FAILURE?
Upon testing `b_open`, `b_read`, and `b_close`, I made the silly mistake of 
passing in a directory rather than a file. This is a good test, though, because 
we should handle if a directory in passed in (aka, `b_open` should report 
failure). Well, something really weird is happening: `b_open` reports failure,
and syslog shows
```sh
Apr 26 14:11:24 kawaiigwentwoo fsshell: Attempt to GetFileInfo a directory
Apr 26 14:11:24 kawaiigwentwoo fsshell: GetFileInfo failed
```
But, my test reports the failure and yet it continues execution with a valid fd:
```C
[DEBUG] b_io.c:136: b_open: FI was NULL
[TEST] test.c:916: TEST_B_io: Successfully opened "/test". Corresponding fd: 0.
```

HOW is `fd` 0 when b_open is returning `INVALID_FD`? I commented out my `b_open`
test, to make it was actually my function doing it. Yes, it is. OK, so how on
earth is that happening?

I added print statements after the NULL guard, and it doesn't get to them, so
it is definitely being caught by the NULL guard.

Well, I thought, is the return error correctfully being assigned?
```C	
if (fi == NULL) { // Check if valid fileInfo.
	DPRINT("FI was NULL.");
	ERR(INVALID_FD, "GetFileInfo failed.");
}
```

We return `INVALID_FD`, which is an int, when we are supposed to be returning
a `b_io_fd`. While they are both integers, and `b_io_fd` is simply a typedef,
I changed it to return `fd`, where `fd = INVALID_FD` instead to ensure there's
nothing undefined going on. This didn't help, sadly, but it was worth a try. (I
looked up why this is okay, and typedefs are simply aliases and nothing more,
so it doesn't matter whether you return the alias or not, as long as they are
the same type.)

So back to square one. Something had to be wrong with my test. I had
already done a passover: I'm returning everything correctly, I check `fd < 0` 
instead of MFS_SUCCESS/FAILURE like previous tests, etc. But I had missed
something critical:
```C
// try opening the file
char *fname = "/test";
int flag = O_RDONLY;
b_io_fd fd;
TPRINT("Trying to open \"%s\".", fname);
if ((try_b_io_open(fname, flag, fd)), fd < 0) {
	ERR(ret, "Failed to b_open(). Exiting test...");
}
```
`b_io_fd` *isn't* a structure, but an alias for an integer. So, I was wrongfully
thinking that when I assigned `fd` in `try_b_io_open` to the parameter, it would
pass back to the main test function's call stack. Nope! That's an integer! We
don't have that in memory, that is simply apart of the stack, and goes bye-bye
as soon as we exit our function. So, THAT'S why `fd` was not reporting as `INVALID_FD`!
It was being assigned it in `try_b_io_open`, but *not* in the main function.
And how is `fd` 0 then? We didn't even assign it! Welcome to the wonderful quirks
of C: an unassigned integer is indeterminate, and we just got "lucky" that it
returned a 0.

Now that I correctly assign it, we have proper test shutdown. 

```C
[DEBUG] b_io.c:136: b_open: FI was NULL.
[TEST] test.c:913: TEST_B_io: Failed to open "/test". Exiting test...
[TEST] TEARDOWN: TEST_B_io
```

# TESTING FS_OPENDIR
## DIR_UPDATE BUG
Whenever we append a new directory, we need to update the grandparent's copy
of the parent directory (i.e., it's new record length). Well, occasionally root
will be the directory we are appending to. But, root does not have a parent. :)
This was changing the newly appended directory's reclen to the parent's reclen..

Analysis of debug output below:
As we can see, we call dir_update and update reclen. But the reclen we are updating
is `test`s, which should not be touched. Further down the callstack, we see this
update in `test`s hex dump. As explained previously, the 11th byte on the last
line of the hex dump is `reclen`. It's two, but we have ONLY added `/test` to
the file system, so `test`s reclen should be two (dot and dot dot).

```bash
[DEBUG] path.c:64: find_in_directory: Found filename match: test
[DEBUG] mfs.c:274: dir_update: idx: 2.
[DEBUG] mfs.c:288: dir_update: pptr[idx].reclen before: 2.
[DEBUG] mfs.c:289: dir_update: self.reclen before: 3.
[DEBUG] mfs.c:291: dir_update: pptr[idx].reclen after: 3.
[DEBUG] mfs.c:292: dir_update: self.reclen after: 3.
[DEBUG] mfs.c:304: dir_update: Successful dir_update.
[DEBUG] mfs.c:511: fs_mkdir: Success.
[TEST] test.c:1848: TEST_OpenDir: ENTERING: try_fs_opendir(/test).
[DEBUG] path.c:126: parse_path: start_dir is rootfs
[DEBUG] path.c:153: parse_path: token1: test
[DEBUG] path.c:45: find_in_directory: dir is rootfs
[DEBUG] path.c:48: find_in_directory: dir is cwd
[DEBUG] path.c:52: find_in_directory: Looking for filename: test
[DEBUG] path.c:56: find_in_directory: Current filename: .
[DEBUG] path.c:56: find_in_directory: Current filename: ..
[DEBUG] path.c:56: find_in_directory: Current filename: test
[DEBUG] path.c:64: find_in_directory: Found filename match: test
[DEBUG] path.c:159: parse_path: idx: 2
[DEBUG] path.c:162: parse_path: Found last component of path: test
[DEBUG] path.c:45: find_in_directory: dir is rootfs
[DEBUG] path.c:48: find_in_directory: dir is cwd
[DEBUG] path.c:52: find_in_directory: Looking for filename: test
[DEBUG] path.c:56: find_in_directory: Current filename: .
[DEBUG] path.c:56: find_in_directory: Current filename: ..
[DEBUG] path.c:56: find_in_directory: Current filename: test
[DEBUG] path.c:64: find_in_directory: Found filename match: test
[DEBUG] path.c:85: load_directory: dir_entry DUMP:
0000u: 74 65 73 74 00 00 00 00  00 00 00 00 00 00 00 00 
0010u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0020u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0030u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0040u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0050u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0060u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0070u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0080u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0090u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
00a0u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
00b0u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
00c0u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
00d0u: 00 00 00 00 00 00 00 00  00 00 00 ed 41 00 00 00 
00e0u: 00 00 00 00 00 00 00 00  00 00 00 04 7b b4 9c 5a 
00f0u: 7b b4 9c 5a 7b b4 9c 5a  51 00 03 00 00 21 00 00
```

To fix this, I changed `dir_update` to do nothing if the parent is root. There's
no parent copy of root to update, so nothing should be done here! Now, we correctly
see `reclen` as 2 in `test`'s hex dump:

```bash
[DEBUG] mfs.c:1051: fs_opendir: child's idx: 2.
[DEBUG] path.c:85: load_directory: dir_entry DUMP:
0000u: 74 65 73 74 00 00 00 00  00 00 00 00 00 00 00 00 
0010u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0020u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0030u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0040u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0050u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0060u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0070u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0080u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0090u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
00a0u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
00b0u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
00c0u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
00d0u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
00e0u: 00 00 00 00 00 00 00 00  00 00 00 04 d6 02 9d 5a 
00f0u: d6 02 9d 5a d6 02 9d 5a  61 00 02 00 00 02 00 00
```

## LOAD_DIRECTORY BUG
Whenever we call `fs_opendir`, we subsequently load the directory from disk
using `load_directory`. But, whenever we do this, we are loading the name as
`.`. We can see this when we call `load_directory`:

```bash
[TEST] test.c:1810: try_fs_opendir: d_name: "test".
[DEBUG] path.c:85: load_directory: dir_entry DUMP:
0000u: 2e 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0010u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0020u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0030u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0040u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0050u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0060u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0070u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0080u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0090u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
00a0u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
00b0u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
00c0u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
00d0u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
00e0u: 00 00 00 00 00 00 00 00  00 00 00 04 d4 bc 9c 5a 
00f0u: d4 bc 9c 5a d4 bc 9c 5a  61 00 02 00 00 02 00 00
```

The first 128 bytes is the filename. Here, we see `2e`. Converted to ASCII,
this is `.`.

We also see it in our debug output:

```bash
[DEBUG] path.c:99: load_directory: dir_entry->filename[0]: t
[DEBUG] path.c:100: load_directory: dir_buffer->filename[0]: .
[TEST] test.c:1822: try_fs_opendir: my_dir->directory->filename[0]: "46".
fsshell: test.c:1823: try_fs_opendir: Assertion `my_dir->directory->filename[i] == actual_name[i]' failed.
```

46 is hex for `.`.

dir->entry is what we pass into load_directory, and dir_buffer is what we return
out. When we `read_data`, it is being put as `.`. A quick fix:

```C
size_t name_len = strlen(dir_entry->filename);
strncpy(dir_buffer->filename, dir_entry->filename, name_len);
```

Now we correctly pass our test:

```bash
[TEST] test.c:1818: try_fs_opendir: my_dir->directory->filename[0]: "t".
[TEST] test.c:1818: try_fs_opendir: my_dir->directory->filename[1]: "e".
[TEST] test.c:1818: try_fs_opendir: my_dir->directory->filename[2]: "s".
[TEST] test.c:1818: try_fs_opendir: my_dir->directory->filename[3]: "t".
```

And we see this reflected in our FAT. Our `ctx->data` provides a hex dump of
the current cluster. At the start, we are at root, and we see `2e` and later
`2e 2e` for `.` and `..`. Then, the next cluster we see `test`. The rest is empty,
so I omitted it for brevity.

```bash
0000u: 2e 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0010u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0020u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0030u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0040u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0050u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0060u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0070u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0080u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0090u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
00a0u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
00b0u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
00c0u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
00d0u: 00 00 00 00 00 00 00 00  00 00 00 ed 41 00 00 00 
00e0u: 00 00 00 00 00 00 00 00  00 00 00 04 f3 06 9d 5a 
00f0u: f3 06 9d 5a f3 06 9d 5a  51 00 03 00 00 21 00 00 
0100u: 2e 2e 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0110u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0120u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0130u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0140u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0150u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0160u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0170u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0180u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0190u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
01a0u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
01b0u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
01c0u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
01d0u: 00 00 00 00 00 00 00 00  00 00 00 ed 41 00 00 00 
01e0u: 00 00 00 00 00 00 00 00  00 00 00 04 f3 06 9d 5a 
01f0u: f3 06 9d 5a f3 06 9d 5a  51 00 02 00 00 20 00 00 
[DEBUG] api.c:181: write_cluster: lba_pos: 81
[DEBUG] api.c:184: write_cluster: lba_count: 1
[DEBUG] api.c:112: traverse_fat: Callback: Exited
[DEBUG] api.c:60: next_cluster: Current cluster: 81
[DEBUG] api.c:61: next_cluster: Next cluster: 82
[DEBUG] api.c:116: traverse_fat: next cluster: 82
[DEBUG] api.c:100: traverse_fat: INVALID_WORD: 65535
[DEBUG] api.c:101: traverse_fat: FREE_CLUSTER: 65525
[DEBUG] api.c:102: traverse_fat: END_OF_FILE: 65528
[DEBUG] api.c:103: traverse_fat: cluster: 82
[DEBUG] api.c:104: traverse_fat: value: 83
[DEBUG] api.c:108: traverse_fat: Callback: Entered
[DEBUG] freespace.c:69: write_data_helper: ctx->data DUMP:
0000u: 74 65 73 74 00 00 00 00  00 00 00 00 00 00 00 00 
0010u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0020u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0030u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0040u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0050u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0060u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0070u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0080u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0090u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
00a0u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
00b0u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
00c0u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
00d0u: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
00e0u: 00 00 00 00 00 00 00 00  00 00 00 04 f3 06 9d 5a 
00f0u: f3 06 9d 5a f3 06 9d 5a  61 00 02 00 00 02 00 00 
```

## DIR_UPDATE ON ROOTFS
While testing this, I created several directories in root to be my first 
iteration test. Upon checking the DDUMPs during that process, we see something 
interesting happening:
```bash
[DEBUG] mfs.c:274: dir_extend: rootfs post DUMP:
0000: 2e 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00
0010: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00
0020: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00
0030: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00
0040: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00
0050: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00
0060: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00
0070: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00
0080: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00
0090: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00
00a0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00
00b0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00
00c0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00
00d0: 00 00 00 00 00 00 00 00  00 00 00 ed 41 00 00 00
00e0: 00 00 00 00 00 00 00 00  00 00 00 04 ec 8a a2 5a
00f0: ec 8a a2 5a ec 8a a2 5a  51 00 05 00 00 23 00 00 # reclen = 05
0100: 2e 2e 00 00 00 00 00 00  00 00 00 00 00 00 00 00
0110: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00
0120: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00
0130: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00
0140: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00
0150: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00
0160: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00
0170: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00
0180: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00
0190: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00
01a0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00
01b0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00
01c0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00
01d0: 00 00 00 00 00 00 00 00  00 00 00 ed 41 00 00 00
01e0: 00 00 00 00 00 00 00 00  00 00 00 04 ec 8a a2 5a
01f0: ec 8a a2 5a ec 8a a2 5a  51 00 02 00 00 20 00 00 # reclen = 02
```

Root is a special directory. It's `DOT_DOT` entry is itself. The way `dir_update`
works, is it finds the parent inside the grandparent. This is because the
grandparent is storing a copy of the parent. Well, on the case that parent is
rootfs, the grandparent is also rootfs. At first, I thought we didn't want to
do anything if the grandparent is rootfs, but I completely forgot that the
`DOT_DOT` entry is also a copy of rootfs and thus is never getting changed.
So, to fix that, 
BUT, we use `find_directory` to get
the index of the parent. Well, the index of root is `0`, because it is itself...

XXX FINISH TALKING ABOUT

## DIR_UPDATE BUG -> CHILD'S DOT_DOT COPY NOT BEING UPDATED
Below is the hexdump for `/test`. We see that it's `DOT_DOT` entry's `reclen`
is only 2. But, at this point in `TEST_OpenDir`, we have opened 3 directories
inside root. So why is `DOT_DOT` only 2?

```bash
[DEBUG] mfs.c:470: dir_update: gpptr DUMP:
0000: 2e 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0010: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0020: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0030: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0040: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0050: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0060: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0070: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0080: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0090: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
00a0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
00b0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
00c0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
00d0: 00 00 00 00 00 00 00 00  00 00 00 ed 41 00 00 00 
00e0: 00 00 00 00 00 00 00 00  00 00 00 04 4f 23 a3 5a 
00f0: 4f 23 a3 5a 4f 23 a3 5a  61 00 03 00 00 04 00 00 
0100: 2e 2e 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0110: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0120: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0130: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0140: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0150: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0160: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0170: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0180: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0190: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
01a0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
01b0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
01c0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
01d0: 00 00 00 00 00 00 00 00  00 00 00 ed 41 00 00 00 
01e0: 00 00 00 00 00 00 00 00  00 00 00 04 4f 23 a3 5a 
01f0: 4f 23 a3 5a 4f 23 a3 5a  51 00 02 00 00 20 00 00 # 2 RECLEN
0200: 64 69 72 00 00 00 00 00  00 00 00 00 00 00 00 00 
0210: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0220: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0230: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0240: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0250: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0260: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0270: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0280: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0290: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
02a0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
02b0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
02c0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
02d0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
02e0: 00 00 00 00 00 00 00 00  00 00 00 04 4f 23 a3 5a 
02f0: 4f 23 a3 5a 4f 23 a3 5a  69 00 02 00 00 03 00 00 
0300: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0310: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0320: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0330: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0340: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0350: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0360: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0370: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0380: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0390: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
03a0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
03b0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
03c0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
03d0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
03e0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
03f0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00
```

Well, because we never update the other directory's copies of `DOT_DOT`. So, I
made a helper routine to do so. Now, we can see test's copy of `DOT_DOT` 
properly set to 5:

```bash
[DEBUG] test.c:2383: TEST_OpenDir: test DUMP:
0000: 2e 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0010: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0020: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0030: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0040: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0050: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0060: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0070: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0080: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0090: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
00a0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
00b0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
00c0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
00d0: 00 00 00 00 00 00 00 00  00 00 00 ed 41 00 00 00 
00e0: 00 00 00 00 00 00 00 00  00 00 00 04 c9 2e a3 5a 
00f0: c9 2e a3 5a c9 2e a3 5a  61 00 03 00 00 04 00 00 
0100: 2e 2e 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0110: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0120: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0130: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0140: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0150: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0160: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0170: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0180: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0190: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
01a0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
01b0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
01c0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
01d0: 00 00 00 00 00 00 00 00  00 00 00 ed 41 00 00 00 
01e0: 00 00 00 00 00 00 00 00  00 00 00 04 c9 2e a3 5a 
01f0: c9 2e a3 5a c9 2e a3 5a  51 00 05 00 00 20 00 00 # RECLEN = 5
0200: 64 69 72 00 00 00 00 00  00 00 00 00 00 00 00 00 
0210: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0220: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0230: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0240: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0250: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0260: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0270: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0280: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0290: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
02a0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
02b0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
02c0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
02d0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
02e0: 00 00 00 00 00 00 00 00  00 00 00 04 c9 2e a3 5a 
02f0: c9 2e a3 5a c9 2e a3 5a  69 00 02 00 00 03 00 00 
0300: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0310: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0320: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0330: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0340: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0350: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0360: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0370: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0380: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
0390: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
03a0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
03b0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
03c0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
03d0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
03e0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
03f0: 00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00 
```
