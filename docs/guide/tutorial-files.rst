#############################
Cleaning Up and Hashing Files
#############################

This tutorial builds a small console program around the LwMQ file and time
functions. The program does these steps:

.. tip::

   Run :ref:`the sample instructions <run-file-utility-samples>` before working through the code.

   Start with ``CleanupFiles`` using its default temporary directory. Compare
   its considered and removed counts. The first runs leave the file beyond
   the junction in place. The final run explicitly follows the junction in
   the test tree.

- It creates a temporary folder tree.
- It deletes files from the tree by name and age with ``LmqCleanupFiles()``,
  and removes the folders that the deletions leave empty.
- It reads the counters of every run.
- It reads file sizes with ``LmqGetFileSizeBytes()``, and computes three
  checksums and a SHA-256 digest with ``LmqHashFile()``.
- It measures its own run time with ``LmqTimeElapsed()``.

The code comes from the ``Files\CleanupFiles`` sample. The
``Files\HashFile`` sample hashes a file that you select. The
``Time\Stopwatch`` sample shows the tick-count functions. See
:doc:`samples` for the build steps and the location of the binaries.

.. contents:: On this page
   :local:
   :depth: 1

What the Program Needs
======================

.. figure:: /diagrams/guide-tutorial-files-cleanup-checklist.svg
   :alt: File cleanup and checksum tutorial. Create a test tree, run cleanup with name and age rules, and review its counters. Hash a selected file independently.
   :width: 515px
   :figclass: lwmq-diagram

Include ``api-lwmq-files.h`` for the file functions and ``api-lwmq-time.h``
for the time functions. Each header adds its import library to the link:
``api-lwmq-files-1-0.lib`` or ``api-lwmq-time-1-0.lib``. At run time, the
program loads ``api-lwmq-files-1-0.dll``, which depends on
``api-lwmq-time-1-0.dll``. The SHA-256 digest needs a CryptoAPI provider;
``CryptAcquireContextW()`` and ``CryptReleaseContext()`` come from
``advapi32.lib``. See :doc:`getting-started` for the SDK include and
library paths.

.. code:: cpp

   #include <api-lwmq-files.h>
   #include <api-lwmq-time.h>

   #include <stdio.h>

   #pragma comment(lib, "advapi32.lib")

   //
   // LmqCleanupFiles() and LmqTimeElapsed() count time in 100-nanosecond
   // units. Every cleanup below gets a budget of 10 seconds.
   //

   #define CLUNKS_PER_SECOND  10000000ULL
   #define CLUNKS_PER_DAY     (24ULL * 60 * 60 * CLUNKS_PER_SECOND)
   #define CLEANUP_TIMEOUT_MS 10000

The 100-nanosecond unit is the unit of ``FILETIME``. ``LmqCleanupFiles()``
takes the minimum file age in this unit, and ``LmqTimeElapsed()`` returns
the difference between two ``FILETIME`` values in it.

The snippets are C. The published headers compile from C and C++, and
``api-lwmq-common.h`` defines ``nullptr`` for C compilers.
``api-lwmq-files.h`` uses the ``HCRYPTPROV`` and ``ALG_ID`` types of
``wincrypt.h``, and ``api-lwmq-common.h`` uses the ``UUID`` type of
``rpc.h``. ``Windows.h`` includes these two headers unless
``WIN32_LEAN_AND_MEAN`` or ``NOCRYPT`` is defined. A program that defines
either macro includes ``Windows.h``, ``rpc.h``, and ``wincrypt.h`` before
the LwMQ headers.
Every LwMQ function on this page returns an ``HRESULT``, except the time
functions, which return a ``UINT64``. Check each ``HRESULT`` with
``FAILED()``, and compare it with a specific code where that code has a
meaning for the program. See :doc:`../api/index` for the
conventions, and :doc:`../api/utilities/files` and
:doc:`../api/utilities/time` for the reference of the two headers.

The Temporary Tree
==================

The sample creates its tree under ``%TEMP%``, or under the folder that
its ``-root`` option names. The names of the root folder and of the
junction target are unique for each run:

.. code:: text

   <root>\old.tmp         written two days ago
   <root>\recent.log
   <root>\locked.tmp      read-only
   <root>\check.txt       "123456789"
   <root>\notes.txt
   <root>\sub\old.log     written two days ago
   <root>\sub\deep\       empty
   <root>\link            junction to <root>-target
   <root>-target\outside.tmp

``LmqCleanupFiles()`` returns ``E_INVALIDARG`` for a ``Path`` that is ``.``
or that starts with ``..`` or ``.\``. So the sample makes the selected
folder absolute with ``GetFullPathNameW()`` before it builds the tree. The
function accepts extended-length paths.

The folders come from ``CreateDirectoryW()`` and the files from
``CreateFileW()`` and ``WriteFile()``; ``locked.tmp`` is created with
``FILE_ATTRIBUTE_READONLY``. To give a file an age, the sample moves its
last write time into the past with ``SetFileTime()``.
``LmqCleanupFiles()`` compares this time with the time its call started:

.. code:: cpp

   static HRESULT AgeFile(HANDLE File, UINT64 Age)
   {
       FILETIME Now;
       FILETIME LastWrite;
       ULARGE_INTEGER Time;
       HRESULT hr;

       GetSystemTimeAsFileTime(&Now);

       Time.LowPart = Now.dwLowDateTime;
       Time.HighPart = Now.dwHighDateTime;

       hr = ULongLongSub(Time.QuadPart, Age, &Time.QuadPart);

       if (FAILED(hr))
       {
           return hr;
       }

       LastWrite.dwLowDateTime = Time.LowPart;
       LastWrite.dwHighDateTime = Time.HighPart;

       if (!SetFileTime(File, nullptr, nullptr, &LastWrite))
       {
           return HRESULT_FROM_WIN32(GetLastError());
       }

       return S_OK;
   }

The sample ages ``old.tmp`` and ``sub\old.log`` this way, by
``2 * CLUNKS_PER_DAY``.

The junction is a directory reparse point that the sample sets with
``FSCTL_SET_REPARSE_POINT``. A junction needs write access to its parent
folder and no privilege. A directory symbolic link needs
``SeCreateSymbolicLinkPrivilege`` or Developer Mode. ``LmqCleanupFiles()``
applies the same rules to both. If the volume or a policy refuses the
junction, the sample reports the result and skips the reparse-point steps.

Sizes and Ages
==============

``LmqGetFileSizeBytes()`` returns the size of a file in bytes. For a file
symbolic link, it follows the link and returns the size of the target
file. ``LmqTimeElapsed()`` subtracts two ``FILETIME`` values: here the
last write time of the file and the current time. The result has the unit
of the ``MinimumAge`` argument of ``LmqCleanupFiles()``:

.. code:: cpp

   static HRESULT DescribeFile(PCWSTR Path)
   {
       ULONGLONG Size;
       WIN32_FILE_ATTRIBUTE_DATA Data;
       FILETIME Now;
       UINT64 Age;
       HRESULT hr;

       hr = LmqGetFileSizeBytes(Path, &Size);

       if (FAILED(hr))
       {
           return hr;
       }

       if (!GetFileAttributesExW(Path, GetFileExInfoStandard, &Data))
       {
           return HRESULT_FROM_WIN32(GetLastError());
       }

       GetSystemTimeAsFileTime(&Now);

       Age = LmqTimeElapsed(&Data.ftLastWriteTime, &Now);

       printf("%ls: %llu bytes, last write %llu s ago\n", Path, Size, Age / CLUNKS_PER_SECOND);

       return S_OK;
   }

For three files of the tree, the sample prints:

.. code:: text

   old.tmp      18 bytes, last write 172800 s ago
   recent.log   15 bytes, last write 0 s ago
   check.txt     9 bytes, last write 0 s ago

``LmqTimeElapsed()`` returns zero when ``Now`` is earlier than ``Then`` or
equal to it. A file whose last write time lies in the future has an age of
zero.

Deleting Files by Name and Age
==============================

The first cleanup deletes the ``*.tmp`` and ``*.log`` files that are at
least one day old, in the root folder and in its subfolders:

.. code:: cpp

   LMQ_CLEANUPFILES_STATS Stats = { 0 };
   HRESULT hr;

   hr = LmqCleanupFiles(Root,
                        L"*.tmp;*.log",
                        CLUNKS_PER_DAY,
                        LMQ_CLEANUPFILES_RECURSE_SUBFOLDERS,
                        CLEANUP_TIMEOUT_MS,
                        &Stats);

   if (FAILED(hr))
   {
       return hr;
   }

The arguments:

- ``Path`` is the folder to clean up. It must exist and cannot contain
  wildcards.
- ``FileSpecList`` is a DOS file specification, or a list of
  specifications separated by semicolons, such as
  ``L"*.tmp;*.mdmp;abc_????.log"``. Pass ``nullptr`` to match all files. A
  specification names files in ``Path`` and, with recursion, in its
  subfolders. It must not contain a path separator (``\``, ``/``, or
  ``:``); a separator returns ``E_INVALIDARG``. The match is not
  case-sensitive and applies to the long file name. Do not end the list
  with a semicolon.
- ``MinimumAge`` is the minimum time since the last write, in
  100-nanosecond units, for a file to be deleted. The function measures
  the age from the last write time of the file to the time its call
  started. Zero considers all files.
- ``Flags`` select the behavior. ``LMQ_CLEANUPFILES_RECURSE_SUBFOLDERS``
  continues into the subfolders of ``Path``. Without it, the function
  considers only the files in ``Path``.
- ``TimeoutMs`` limits the run time of the call, in milliseconds.
- ``Stats`` optionally receives the counters of the call.

After this run, ``old.tmp`` and ``sub\old.log`` are gone. ``recent.log``
and ``locked.tmp`` match a specification. Their age is below the threshold. ``check.txt``
and ``notes.txt`` match no specification. ``outside.tmp`` is behind the
junction, which the function does not enter.

Reading the Counters
====================

``LMQ_CLEANUPFILES_STATS`` holds six counters:

- ``FilesConsidered``: the files the function examined.
- ``FilesRemoved`` and ``FilesRemovedSizeBytes``: the deleted files and
  their total size in bytes.
- ``FoldersVisited``: the folders the function listed, the root folder
  included.
- ``FoldersRemoved``: the folders the function removed, the root folder
  included.
- ``ElapsedTimeMs``: the run time of the call, in milliseconds.

The function zeroes the structure first. On return, also on failure, the
structure holds the counts of the work done before the return. After
``HRESULT_FROM_WIN32(WAIT_TIMEOUT)`` or ``E_ACCESSDENIED``, the counters
tell how far the cleanup went. Pass ``nullptr`` when the counters are not
needed.

.. code:: cpp

   static void PrintStats(const LMQ_CLEANUPFILES_STATS* Stats)
   {
       printf("Files: %u considered, %u removed, %llu bytes. Folders: %u visited, %u removed. Elapsed: %u ms.\n",
              Stats->FilesConsidered,
              Stats->FilesRemoved,
              Stats->FilesRemovedSizeBytes,
              Stats->FoldersVisited,
              Stats->FoldersRemoved,
              Stats->ElapsedTimeMs);
   }

For the first cleanup, the counters read:

.. code:: text

   Files: 6 considered, 2 removed, 30 bytes. Folders: 3 visited, 0 removed.

The six files are the five files of the root folder and ``sub\old.log``.
The three folders are the root, ``sub``, and ``sub\deep``. The junction is
not visited. The elapsed time follows on the same line of the sample
output; it depends on the machine.

Read-Only Files
===============

Without ``LMQ_CLEANUPFILES_DELETE_READONLY_FILES``, a matching read-only
file stops the cleanup with ``E_ACCESSDENIED``. The counters hold the work
done before the failure. ``LMQ_CLEANUPFILES_IGNORE_FILE_DELETION_ERRORS``
skips such a file instead, as it skips any other file that cannot be
deleted, and the call continues. With
``LMQ_CLEANUPFILES_DELETE_READONLY_FILES``, the function clears the
read-only attribute and deletes the file. If the deletion fails anyway,
the function restores the read-only attribute.

.. code:: cpp

   //
   // locked.tmp is read-only: the cleanup stops with E_ACCESSDENIED.
   //

   hr = LmqCleanupFiles(Root,
                        L"*.tmp",
                        0,
                        0,
                        CLEANUP_TIMEOUT_MS,
                        &Stats);

   if (hr != E_ACCESSDENIED)
   {
       return FAILED(hr) ? hr : E_UNEXPECTED;
   }

   PrintStats(&Stats);

   //
   // The flag clears the attribute and deletes the file.
   //

   hr = LmqCleanupFiles(Root,
                        L"*.tmp",
                        0,
                        LMQ_CLEANUPFILES_DELETE_READONLY_FILES,
                        CLEANUP_TIMEOUT_MS,
                        &Stats);

   if (FAILED(hr))
   {
       return hr;
   }

   PrintStats(&Stats);

``locked.tmp`` is the only ``*.tmp`` file left in the root folder, and
these calls do not recurse:

.. code:: text

   Files: 1 considered, 0 removed, 0 bytes. Folders: 1 visited, 0 removed.
   Files: 1 considered, 1 removed, 14 bytes. Folders: 1 visited, 0 removed.

Removing Empty Folders
======================

Three flags remove folders. They act on the folders that the call visits,
so the subfolder flags need ``LMQ_CLEANUPFILES_RECURSE_SUBFOLDERS``:

- ``LMQ_CLEANUPFILES_DELETE_EMPTY_SUBFOLDERS`` removes every empty
  subfolder, also one that was empty before the call.
- ``LMQ_CLEANUPFILES_DELETE_SUBFOLDERS_LEFT_EMPTY`` removes only the
  subfolders that the deletions of this call leave empty.
- ``LMQ_CLEANUPFILES_DELETE_ROOT_FOLDER_IF_EMPTY`` removes ``Path`` itself
  when it is empty at the end of the call.

The first two flags exclude each other; together they return
``E_INVALIDARG``. A folder that is not empty stays; this is not an error.
``LMQ_CLEANUPFILES_ALSO_AGE_FOLDERS`` applies ``MinimumAge`` to the last
write time of the folder itself, the root folder included, whatever the
file specification. It needs one of the three folder flags; without one,
the call returns ``E_INVALIDARG``.

.. code:: cpp

   hr = LmqCleanupFiles(Root,
                        L"*.log",
                        0,
                        LMQ_CLEANUPFILES_RECURSE_SUBFOLDERS | LMQ_CLEANUPFILES_DELETE_EMPTY_SUBFOLDERS,
                        CLEANUP_TIMEOUT_MS,
                        &Stats);

   if (FAILED(hr))
   {
       return hr;
   }

   PrintStats(&Stats);

This call deletes ``recent.log``. ``sub\deep`` is empty and goes first;
then ``sub``, which is left empty, goes too:

.. code:: text

   Files: 3 considered, 1 removed, 15 bytes. Folders: 3 visited, 2 removed.

Two aggregate flags combine the common options. ``LMQ_CLEANUPFILES_DEFAULT``
recurses, deletes read-only files, removes the subfolders left empty, and
ignores file deletion and folder access errors.
``LMQ_CLEANUPFILES_TRY_DELETING_EVERYTHING`` recurses, deletes read-only
files, removes every empty subfolder and the root folder when it is left
empty, and ignores the same errors.
``LMQ_CLEANUPFILES_IGNORE_FOLDER_ACCESS_ERRORS`` continues past a folder
that the caller cannot list. Neither aggregate includes
``LMQ_CLEANUPFILES_FOLLOW_REPARSE_POINTS`` or
``LMQ_CLEANUPFILES_ALSO_AGE_FOLDERS``.

Junctions, Links, and Mount Points
==================================

By default, the function does not enter a subfolder that is a link to
another location: a directory junction, a directory symbolic link, or a
volume mount point. Their targets can be outside ``Path``. The function does
not follow or remove such a link. So the folder that contains the link is
not empty, and it stays. Other reparse-point folders, such as cloud file
placeholders, hold their own content. The function handles them as regular
subfolders. A file symbolic link is a file. When it matches the filters,
the function deletes the link itself, and its target stays. If ``Path``
itself is a link, the function follows it. With
``LMQ_CLEANUPFILES_DELETE_ROOT_FOLDER_IF_EMPTY``, it removes the link, and
the target stays.

.. code:: cpp

   hr = LmqCleanupFiles(Root,
                        nullptr,
                        0,
                        LMQ_CLEANUPFILES_TRY_DELETING_EVERYTHING,
                        CLEANUP_TIMEOUT_MS,
                        &Stats);

   if (FAILED(hr))
   {
       return hr;
   }

   PrintStats(&Stats);

This call deletes the two files left in the root folder, ``check.txt``
and ``notes.txt``. The junction stays, ``outside.tmp`` in its target
stays, and the root folder is not empty, so it stays as well:

.. code:: text

   Files: 2 considered, 2 removed, 14 bytes. Folders: 1 visited, 0 removed.

``LMQ_CLEANUPFILES_FOLLOW_REPARSE_POINTS`` enters links as it enters
regular subfolders. The function then deletes the matching files in their
targets, also outside ``Path``. When a folder flag applies, it removes the
link, not its target, and it removes the link also when the target still
holds files. The flag is never part of an aggregate: pass it explicitly.

.. code:: cpp

   hr = LmqCleanupFiles(Root,
                        nullptr,
                        0,
                        LMQ_CLEANUPFILES_TRY_DELETING_EVERYTHING | LMQ_CLEANUPFILES_FOLLOW_REPARSE_POINTS,
                        CLEANUP_TIMEOUT_MS,
                        &Stats);

   if (FAILED(hr))
   {
       return hr;
   }

   PrintStats(&Stats);

The function enters the junction, deletes ``outside.tmp``, removes the
junction, and then removes the empty root folder. The target folder
itself stays; the sample removes it with a separate call on that folder:

.. code:: text

   Files: 1 considered, 1 removed, 24 bytes. Folders: 2 visited, 2 removed.

The Timeout
===========

``TimeoutMs`` is the maximum run time of the call. Pass ``INFINITE`` to
disable it. When the time runs out, the function returns
``HRESULT_FROM_WIN32(WAIT_TIMEOUT)``, and the counters hold the work done
until then. A value of zero returns ``HRESULT_FROM_WIN32(WAIT_TIMEOUT)``
before any work; the sample uses it to show that nothing is deleted:

.. code:: cpp

   hr = LmqCleanupFiles(Root,
                        nullptr,
                        0,
                        LMQ_CLEANUPFILES_DEFAULT,
                        0,
                        &Stats);

   if (hr != HRESULT_FROM_WIN32(WAIT_TIMEOUT))
   {
       return FAILED(hr) ? hr : E_UNEXPECTED;
   }

   PrintStats(&Stats);

.. code:: text

   Files: 0 considered, 0 removed, 0 bytes. Folders: 0 visited, 0 removed.

Give a scheduled cleanup a budget that fits its maintenance window, and
log the counters when the call returns ``HRESULT_FROM_WIN32(WAIT_TIMEOUT)``.
A later call examines the files that are left.

Access Rights and Trust
=======================

The function deletes files with the access rights of the caller. It needs
no general elevation; access depends on the ACLs of the files and
folders, and elevation does not grant access to every file. See
:doc:`permissions`.

.. important::

    When a privileged caller cleans a folder tree, principals with fewer
    rights must not have write access to that tree. The function examines
    each subfolder, then opens it by name. Between these two steps, a
    principal with write access to the tree can replace the subfolder with
    a link. The function then follows the link. Do not run the function with
    elevated privileges on a tree that less trusted principals can write to
    during the run.

When the folder tree is too deep for the stack of the calling thread, the
function stops with ``HRESULT_FROM_WIN32(ERROR_STACK_OVERFLOW)``.

Checksums of a File
===================

``LmqHashFile()`` hashes the content of a file. For a file symbolic link,
it follows the link and hashes the target file. ``AlgID`` selects the
algorithm: ``CALG_CRC32C``, ``CALG_ZIPCRC``, and ``CALG_ADLER`` are defined
in ``api-lwmq-files.h`` and select the CRC-32C, ZIP CRC-32, and Adler-32
checksums. A checksum is four bytes, written in big-endian order: the most
significant byte first. The checksum algorithms ignore the ``Provider``
argument. ``HashLength`` holds the buffer capacity on input and the number
of bytes written on success. ``FileSizeBytes`` is an optional output for
the file size.

.. code:: cpp

   static HRESULT PrintChecksum(PCSTR Algorithm, PCWSTR File, ALG_ID AlgID)
   {
       BYTE Checksum[4];
       UINT32 Length = sizeof(Checksum);
       HRESULT hr;

       //
       // The checksum algorithms ignore the provider. The file size is an
       // optional output.
       //

       hr = LmqHashFile(File,
                        0,
                        AlgID,
                        Checksum,
                        &Length,
                        nullptr);

       if (FAILED(hr))
       {
           return hr;
       }

       if (Length != sizeof(Checksum))
       {
           return E_UNEXPECTED;
       }

       printf("%-11s %02x %02x %02x %02x\n", Algorithm, Checksum[0], Checksum[1], Checksum[2], Checksum[3]);

       return S_OK;
   }

The sample checks the three checksums of ``check.txt``, whose content is
``123456789``, against reference values:

.. code:: cpp

   hr = PrintChecksum("CRC-32C", CheckFile, CALG_CRC32C);

   if (SUCCEEDED(hr))
   {
       hr = PrintChecksum("ZIP CRC-32", CheckFile, CALG_ZIPCRC);
   }

   if (SUCCEEDED(hr))
   {
       hr = PrintChecksum("Adler-32", CheckFile, CALG_ADLER);
   }

   if (FAILED(hr))
   {
       return hr;
   }

.. list-table::
   :header-rows: 1
   :widths: 25 25 50

   * - Algorithm
     - ``AlgID``
     - Bytes for ``123456789``
   * - CRC-32C
     - ``CALG_CRC32C``
     - ``e3 06 92 83``
   * - ZIP CRC-32
     - ``CALG_ZIPCRC``
     - ``cb f4 39 26``
   * - Adler-32
     - ``CALG_ADLER``
     - ``09 1e 01 de``

An empty file returns ``HRESULT_FROM_WIN32(ERROR_FILE_INVALID)``. A buffer
of fewer than four bytes returns
``HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER)`` and sets ``HashLength``
to 4, before the function reads the file.

Checksums detect accidental changes. When the application must verify the
sender of data or detect deliberate changes, use a cryptographic
authentication construction instead; see :doc:`supporting-features` and
:doc:`../api/hashing`.

A SHA-256 Digest
================

For a cryptographic hash, ``AlgID`` is a CryptoAPI hash algorithm such as
``CALG_SHA_256``, and ``Provider`` is a CryptoAPI provider that supports
it. The sample acquires a ``PROV_RSA_AES`` provider with
``CRYPT_VERIFYCONTEXT`` and releases it after use. A ``HashLength`` of
zero asks for the required length: the
function returns ``HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER)`` and
sets ``HashLength`` to the necessary size before it reads the file. The
function checks for an empty file first; an empty file returns
``HRESULT_FROM_WIN32(ERROR_FILE_INVALID)`` also from this query.

.. code:: cpp

   static HRESULT PrintSha256(PCWSTR File, HCRYPTPROV Provider)
   {
       BYTE Digest[32];
       UINT32 Length = 0;
       UINT32 Index;
       HRESULT hr;

       //
       // A buffer length of zero asks for the required length. The function
       // reports it before it reads the file.
       //

       hr = LmqHashFile(File,
                        Provider,
                        CALG_SHA_256,
                        Digest,
                        &Length,
                        nullptr);

       if (hr != HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER))
       {
           return FAILED(hr) ? hr : E_UNEXPECTED;
       }

       if (Length != sizeof(Digest))
       {
           return E_UNEXPECTED;
       }

       hr = LmqHashFile(File,
                        Provider,
                        CALG_SHA_256,
                        Digest,
                        &Length,
                        nullptr);

       if (FAILED(hr))
       {
           return hr;
       }

       printf("SHA-256 ");

       for (Index = 0; Index < Length; Index++)
       {
           printf("%02x", Digest[Index]);
       }

       printf("\n");

       return S_OK;
   }

The caller owns the provider. Acquire it, hash, and release it, and check
the result of every step:

.. code:: cpp

   HCRYPTPROV Provider = 0;
   HRESULT hr;

   if (!CryptAcquireContextW(&Provider, nullptr, nullptr, PROV_RSA_AES, CRYPT_VERIFYCONTEXT))
   {
       return HRESULT_FROM_WIN32(GetLastError());
   }

   hr = PrintSha256(CheckFile, Provider);

   if (!CryptReleaseContext(Provider, 0))
   {
       return HRESULT_FROM_WIN32(GetLastError());
   }

   if (FAILED(hr))
   {
       return hr;
   }

For ``check.txt``, the sample prints that SHA-256 needs a buffer of 32
bytes, and then the digest
``15e2b0d3c33891ebb0f1ef609ec419420c20e320ce94c65fbc8c3312448eb225``.

The ``Files\HashFile`` sample hashes the file named on its command line
with one call. It passes a 32-byte buffer and the optional
``FileSizeBytes`` output, and prints the size and the SHA-256 digest of
the file.

Measuring the Run
=================

The sample reads a ``FILETIME`` with ``GetSystemTimePreciseAsFileTime()``
when it starts and another one when it ends. ``LmqTimeElapsed()`` returns
their difference in 100-nanosecond units; divide by 10,000 for
milliseconds:

.. code:: cpp

   FILETIME Started;
   FILETIME Finished;

   GetSystemTimePreciseAsFileTime(&Started);

   //
   // Create the tree, hash check.txt, and run the cleanups.
   //

   GetSystemTimePreciseAsFileTime(&Finished);

   printf("Done in %.1f ms (LmqTimeElapsed on two FILETIMEs).\n", LmqTimeElapsed(&Started, &Finished) / 10000.0);

Use ``FILETIME`` values for calendar timestamps, such as file times and the
system time. For interval measurements, ``LmqGetTickCountNs()`` supplies
tick counts in nanoseconds, and ``LmqTimeElapsedNs()`` and
``LmqTimeElapsedNsSince()`` subtract them. The ``Time\Stopwatch`` sample
sleeps for 10 ms and prints the measured interval, which can be longer than
the requested sleep. It also shows that reversed tick counts give zero, with
no unsigned underflow. Subtract values from the same clock and use the
matching units. See :doc:`../api/utilities/time`.

Putting It Together
===================

The sample runs these steps in order, and stops at the first failure:

1. Make the parent folder absolute and build the tree, with aged files,
   a read-only file, and the junction.
2. Print the sizes and ages of ``old.tmp``, ``recent.log``, and
   ``check.txt`` with ``LmqGetFileSizeBytes()`` and ``LmqTimeElapsed()``.
3. Print the three checksums of ``check.txt``, then acquire a provider,
   print the SHA-256 digest, and release the provider.
4. Call ``LmqCleanupFiles()`` in this order, and after each call, print the
   counters and check which items are gone:

   - With a timeout of zero.
   - With two specifications and a minimum age.
   - Without and then with ``LMQ_CLEANUPFILES_DELETE_READONLY_FILES``.
   - With ``LMQ_CLEANUPFILES_DELETE_EMPTY_SUBFOLDERS``.
   - With ``LMQ_CLEANUPFILES_TRY_DELETING_EVERYTHING``, without and with
     ``LMQ_CLEANUPFILES_FOLLOW_REPARSE_POINTS``.
5. Remove the junction target with
   ``LMQ_CLEANUPFILES_TRY_DELETING_EVERYTHING`` and a null ``Stats``.
6. Print the elapsed time of the run.

When a step fails, the sample removes what is left of the tree with
``LMQ_CLEANUPFILES_TRY_DELETING_EVERYTHING | LMQ_CLEANUPFILES_FOLLOW_REPARSE_POINTS``
on the root and on the target folder. It treats
``HRESULT_FROM_WIN32(ERROR_PATH_NOT_FOUND)`` as already removed. If that
cleanup also fails, it names the folders to remove by hand. It returns a
nonzero exit code.

.. _run-file-utility-samples:

Running the Samples
===================

Build the samples solution as described in :doc:`samples`. The binaries
are in the ``bin`` subfolder of the samples folder, for example
``bin\CleanupFiles\x64\Release``. The samples need no elevation.

.. code:: text

   CleanupFiles
   CleanupFiles -root D:\Scratch

   HashFile D:\Data\orders.db

   Stopwatch

``CleanupFiles`` creates its tree under ``%TEMP%``. ``-root`` selects
another parent folder. Each run prints these items: the paths of the tree;
the sizes and ages; the checksums and the digest with their reference
checks; the counters of every cleanup with the items it removed; and the
elapsed time. ``HashFile`` needs the path of an existing, nonempty file.

The X-Utils installer provides ``xdel.exe``, a command-line tool built on
``LmqCleanupFiles()``, and ``xhash.exe`` for file checksums and hashes.
See :doc:`tools`.

Return Codes
============

``LmqCleanupFiles()`` returns:

- ``S_OK`` on success. A folder that cannot be removed because it is not
  empty does not change the result.
- ``E_INVALIDARG`` in these conditions:

  - Unknown flags.
  - ``LMQ_CLEANUPFILES_DELETE_EMPTY_SUBFOLDERS`` together with
    ``LMQ_CLEANUPFILES_DELETE_SUBFOLDERS_LEFT_EMPTY``.
  - ``LMQ_CLEANUPFILES_ALSO_AGE_FOLDERS`` without a folder deletion flag.
  - An empty ``Path``, or a ``Path`` that is ``.`` or starts with ``..`` or
    ``.\``.
  - A path separator in ``FileSpecList``.
- ``HRESULT_FROM_WIN32(ERROR_PATH_NOT_FOUND)`` when ``Path`` does not
  exist.
- ``HRESULT_FROM_WIN32(WAIT_TIMEOUT)`` when the timeout expired, or when
  ``TimeoutMs`` is zero.
- ``HRESULT_FROM_WIN32(ERROR_STACK_OVERFLOW)`` when the folder tree is too
  deep for the stack of the calling thread.
- Other file system errors as ``HRESULT`` values, such as
  ``E_ACCESSDENIED`` for a read-only file without
  ``LMQ_CLEANUPFILES_DELETE_READONLY_FILES``.

``LmqGetFileSizeBytes()`` returns ``S_OK`` or a file I/O error as an
``HRESULT``. ``LmqHashFile()`` returns one of these values: ``S_OK``;
``HRESULT_FROM_WIN32(ERROR_FILE_INVALID)`` for an empty file;
``HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER)`` for a buffer that is too
small; a file I/O or CryptoAPI error as an ``HRESULT``.
